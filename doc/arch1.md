# Архитектура и описание кода многоисточникового текстового редактора

Ниже — подробное описание того, что уже реализовано, зачем каждая часть существует и как части связаны. Описание разбито по слоям: модель данных, менеджер секций, виджет, отладочные средства, отрисовка разделителей.

---

## 1. Общая идея и инварианты

Задача: один виджет редактирует текст, который логически состоит из нескольких **секций** (областей). Секция соответствует одному источнику данных; при сохранении текст каждой секции уходит в свой источник. При этом редактирование остаётся «сквозным»: выделение, копирование, поиск, прокрутка работают через границы секций.

Ключевое архитектурное решение — **не создавать отдельный `QTextDocument` на секцию и не использовать вложенные фреймы**. Вместо этого:

- весь виджет работает с **одним `QTextDocument`**;
- каждая секция — это **непрерывный диапазон `QTextBlock`**;
- принадлежность блока к секции хранится в **`QTextBlockUserData`** каждого блока;
- разделительные линии — **чисто визуальные**, рисуются в `paintEvent` и не являются частью документа.

Отсюда следуют инварианты, которые код старается поддерживать:

1. **Каждый блок документа помечен** `QTextSectionBlockData` с некоторым `sectionId`.
2. **Блоки одной секции идут подряд**; секции в документе расположены в том же порядке, что и в `m_sections`.
3. **`sectionId` стабилен**: он не меняется при вставке/удалении/перестановке и не переиспользуется после удаления. Это позволяет внешнему коду хранить ссылки на секцию, не боясь, что индекс «съедет».
4. **Пустая секция — это как минимум один пустой блок** с её `sectionId`. Удаление всего текста секции не удаляет саму секцию — это решение остаётся за программистом.

---

## 2. Слой модели данных

### `core/QTextSectionItem.h`

Публичный handle секции. Содержит:

- `sectionId` — стабильный целочисленный идентификатор (монотонно растёт, не переиспользуется);
- `title` — человекочитаемое имя (для UI);
- `externalData` (`void*`) — привязка к внешним данным программы;
- `roles` (`QVariantMap`) — произвольные роли по аналогии с `QTreeWidgetItem`.

`AreaManager` владеет объектами `QTextSectionItem` и возвращает невладеющие указатели. После `removeSection` указатель становится висячим — это нужно помнить.

### `core/QTextSectionBlockData.h`

Наследник `QTextBlockUserData`. Хранит только `sectionId`. Прикрепляется к каждому блоку через `QTextBlock::setUserData()`.

Почему именно `QTextBlockUserData`, а не, например, `QTextFormat` с пользовательским свойством: `QTextBlockUserData` — штатный механизм Qt для привязки произвольных данных к блоку, он переживает редактирование текста внутри блока и не влияет на форматирование. Минус — он **не участвует в undo-стеке** `QTextDocument`: после undo структура `sectionId` может разойтись с текстом. Это известное ограничение, отмеченное как TODO.

---

## 3. `AreaManager` — управление секциями

`core/AreaManager.h/.cpp`. `QObject`, работает **только с `QTextDocument` и `QTextCursor`**, ничего не знает о виджете. Это позволяет использовать его и с `QTextEdit`, и с `QPlainTextEdit`, и в тестах без GUI.

### Жизненный цикл

- `attach(QTextDocument*)` — привязывает менеджер к документу. Если документ уже непустой, всё его содержимое заворачивается в одну секцию (`adoptExistingDocument()`), чтобы инвариант «каждый блок помечен» выполнялся с самого начала.
- `detach()` — снимает `QTextSectionBlockData` с блоков (только свои, чужие `userData` не трогает), удаляет `QTextSectionItem`, обнуляет указатель на документ.

### Основные операции

**`insertSection(index, text)`** — вставляет новую секцию в позицию `index`. Логика разветвляется:

- документ пуст — помечается единственный существующий блок;
- `index == size` — новый блок вставляется после последнего блока последней секции;
- `index == 0` — вставка в начало (самая сложная ветка, см. ниже);
- иначе — новый блок вставляется после последнего блока секции `index - 1`.

Все модификации обёрнуты в `QTextCursor::beginEditBlock()/endEditBlock()`, чтобы одна операция была одним шагом undo.

**`addSection(text)`** — это `insertSection(size, text)`.

**`removeSection(index)`** — удаляет блоки секции вместе с разделительным блоком между соседними секциями, чтобы не оставалось «висячих» пустых блоков. После удаления выполняется «реадопция» осиротевших блоков (например, пустого блока, который мог остаться после `removeSelectedText`) — они привязываются к ближайшей выжившей секции. Если удаляется единственная секция, документ очищается, но остаётся один пустой блок, чтобы документ оставался валидным.

**`swapSections(a, b)`** — реализовано через перезапись текста: текст секции A заменяется текстом B и наоборот (`rewriteSectionText`), а указатели `QTextSectionItem*` в `m_sections` меняются местами. Это надёжнее, чем пытаться переставлять блоки через `QTextCursor` (который не умеет перемещать диапазоны). Следствие: `sectionId` «переезжает» вместе с текстом, то есть после swap идентификаторы привязаны к содержимому, а не к позиции. Если нужно наоборот — логику надо инвертировать.

**`moveSection(from, to)`** — извлекает текст секции, удаляет её блоки (`removeBlocksOfSection`, не трогая `QTextSectionItem*`), затем вставляет блоки в новую позицию с тем же `sectionId` (`insertSectionBlocksAt`). Объект `QTextSectionItem*` переиспользуется, поэтому внешние указатели на него остаются валидными.

**`clearSections()`** — очищает документ и удаляет все `QTextSectionItem`.

### Навигация и доступ

- `sectionCount()`, `section(index)`, `indexOfSection(item)` — тривиальный доступ к `m_sections`.
- `sectionById(sectionId)` — поиск по стабильному id.
- `sectionIdForBlock(block)` — извлекает `sectionId` из `QTextSectionBlockData` блока (или `-1`).
- `sectionText(index)` — возвращает текст секции, собирая его из диапазона блоков через `QTextCursor::selectedText()`. `QChar::ParagraphSeparator` заменяется на `\n`, чтобы получить обычный многострочный текст.
- `sectionCursor(index)` — возвращает `QTextCursor`, выделяющий всю секцию (нужно для rich text: `cursor.selection().toHtml()`).
- `separatorBlockNumbers()` — возвращает номера первых блоков всех секций, начиная со второй. Это «логические» координаты разделителей; виджет переводит их в пиксели.

### Сигналы

`sectionsChanged()`, `sectionInserted(index)`, `sectionRemoved(index)`, `sectionMoved(from, to)`. Виджет подключает `sectionsChanged()` к `viewport()->update()`, чтобы линии перерисовывались после операций.

### Важное ограничение: undo

`QTextBlock::setUserData()` не участвует в undo-стеке `QTextDocument`. Если пользователь нажмёт Ctrl+Z после `insertSection`, текст откатится, а `m_sections` и `sectionId` блоков — нет. Структура разойдётся. Для первого этапа это задокументировано как TODO; правильное решение — либо перестраивать `m_sections` по `contentsChanged`/`undoCommandAdded`, либо ввести собственный `QUndoStack` поверх операций менеджера.

---

## 4. `MultiSourceTextWidget` — шаблонный базовый класс

`widgets/MultiSourceTextWidget.h`. Шаблон `template<typename BaseWidget>`, инстанцируется как `MultiSourceTextWidget<QTextEdit>` и `MultiSourceTextWidget<QPlainTextEdit>`. Это позволяет писать логику секций один раз и не дублировать её между rich- и plain-режимами.

Содержит:

- `AreaManager* m_areaManager` — создаётся в конструкторе, подключается к `this->document()`;
- делегирующие методы `addSection`, `insertSection`, `removeSection`, `swapSections`, `moveSection`, `clearSections`, `sectionCount`, `section`, `indexOfSection` — просто вызывают соответствующие методы менеджера;
- `currentSection()` — определяется по позиции курсора: `this->textCursor().block()` → `sectionIdForBlock()` → `sectionById()`. Живёт в виджете, потому что `QTextDocument` не знает о курсоре;
- `sectionAt(const QPoint&)` — пока заглушка; правильная реализация — через `cursorForPosition(pos)` → `block()` → `sectionIdForBlock()`;
- `paintEvent` — вызывает `BaseWidget::paintEvent(event)` (рисует текст), затем `drawSectionSeparators(event)`.

### Отрисовка разделителей

`drawSectionSeparators`:

1. Берёт `separatorBlockNumbers()` из менеджера.
2. Для каждого номера находит `QTextBlock` через `document()->findBlockByNumber(n)`.
3. Переводит блок в Y-координату viewport через `blockTopInViewport(block)`.
4. Рисует горизонтальную линию `QPainter::drawLine` по всей ширине viewport, если Y попадает в перерисовываемую область `event->rect()`.

`blockTopInViewport` использует `if constexpr (std::is_same_v<BaseWidget, QPlainTextEdit>)`, потому что геометрия блока в двух движках разная:

- **`QPlainTextEdit`**: `blockBoundingGeometry(block).translated(contentOffset()).top()` — прямоугольник блока в координатах документа плюс смещение прокрутки.
- **`QTextEdit`**: `document()->documentLayout()->blockBoundingRect(block).top() + contentOffset().y()` — прямоугольник из layout документа плюс смещение.

Альтернатива, которая работает для обоих классов без `if constexpr` — `this->cursorRect(QTextCursor(block)).top()`. Она точнее и проще, но создаёт `QTextCursor` на каждый блок; при десятках секций это несущественно. Если линии окажутся смещены на несколько пикселей, стоит переключиться на неё.

`QPainter painter(this->viewport())` — рисовать нужно в viewport, потому что `cursorRect`/`contentOffset` возвращают координаты viewport, а `QAbstractScrollArea` пересылает событие отрисовки viewport в `paintEvent` виджета.

---

## 5. Конкретные типы виджетов

`widgets/RichMultiSourceWidget.h` и `widgets/PlainMultiSourceWidget.h` — **настоящие классы**, а не `using`-псевдонимы:

```cpp
class RichMultiSourceWidget : public MultiSourceTextWidget<QTextEdit>
{
public:
    using MultiSourceTextWidget<QTextEdit>::MultiSourceTextWidget;
};
```

Причина: псевдонимы нельзя предобъявить вперёд (`class RichMultiSourceWidget;`), что приводило к `C2371 redefinition`. Настоящие классы с inheriting constructors (`using Base::Base;`) решают проблему и оставляют возможность позже добавить специфичные для типа виджета методы (настройки rich text, параметры построчной прокрутки) без ломки шаблона.

---

## 6. `BlockInspector` — отладочная панель

`widgets/BlockInspector.h/.cpp`. Виджет со списком `QListWidget`, который показывает все блоки документа в реальном времени. Подключается к `QTextDocument::contentsChanged()` и обновляется при любом изменении.

Каждая строка списка формируется `blockInfo(block)`:

```
#0 pos=0 len=10 [section=1] "inserted 1"
```

где:

- `#N` — `blockNumber()`;
- `pos` — `position()` (символьная позиция начала блока в документе);
- `len` — `length()` (длина блока в символах, включая разделитель);
- `[section=K]` — `sectionId` из `QTextSectionBlockData`, либо `foreign` (чужой `userData`), либо `none`;
- текст блока, обрезанный до 40 символов.

По клику на строке `onItemClicked(row)` печатает в `qDebug()` подробности: позицию, длину, текст, `isValid`, `isVisible`, `properties()` формата блока и символа, содержимое `userData`, номера соседних блоков (`next`/`previous`).

Этот инструмент — главный способ понять, что реально происходит в документе после операций с секциями, не прибегая к догадкам. Именно с его помощью предполагается диагностировать проблему `insertSection`, где при вставке в начало появляются пустые блоки и сливается текст.

---

## 7. `MainWindow` — сборка UI

`mainwindow.h/.cpp`. Создаёт:

- два редактора: `RichMultiSourceWidget` и `PlainMultiSourceWidget`;
- два `BlockInspector`, каждый привязан к документу своего редактора;
- `QSplitter`-ы: внутри каждой панели `[inspector | editor]`, и корневой splitter между rich- и plain-панелями;
- меню `File` (New → close) и `Edit` (Undo/Redo — пока заглушки без подключения к документу);
- отладочное меню `Debug` (см. ниже).

### Отладочное меню `Debug`

Строится в `buildDebugMenu()`, изолировано, чтобы потом удалить одним куском. Пункты:

- `Add section to rich/plain widget` — `addSection("new section")`;
- `Insert 3 sections at top of rich widget` — три `insertSection(0, ...)`;
- `Remove last/current section (rich)` — удаление по индексу или по `currentSection()`;
- `Swap first and last section (rich)`;
- `Move current section up/down (rich)`;
- `Dump rich/plain structure` — печатает в `qDebug()` количество секций, для каждой `sectionId` и `sectionText(i)`, а также `separatorBlockNumbers()`;
- `Clear rich sections`.

После каждого действия вызывается `viewport()->update()`, чтобы линии перерисовались (хотя `sectionsChanged()` уже подключён к `update()` — вызов избыточен, но безвреден).

---

## 8. Поток данных при типичной операции

Пример: `Insert 3 sections at top of rich widget`.

1. `MainWindow` вызывает `m_richWidget->insertSection(0, "inserted 1")`.
2. `MultiSourceTextWidget::insertSection` делегирует в `AreaManager::insertSection(0, text)`.
3. `AreaManager` создаёт `QTextSectionItem` с новым `sectionId`, вставляет блок в документ через `QTextCursor`, помечает его `QTextSectionBlockData`, пишет текст, вставляет `QTextSectionItem` в `m_sections` на позицию 0, эмитит `sectionInserted(0)` и `sectionsChanged()`.
4. `sectionsChanged()` подключён к `viewport()->update()` — виджет перерисовывается.
5. `paintEvent` вызывает `drawSectionSeparators`, который берёт `separatorBlockNumbers()`, переводит номера блоков в Y и рисует линии.
6. Параллельно `BlockInspector` получает `QTextDocument::contentsChanged()` и перестраивает список блоков — вы сразу видите, какие блоки появились, какие пустые, где `sectionId`, а где `none`.

---

## 9. Известные проблемы и что дальше

**Проблема с `insertSection` в начало.** При вставке в `index == 0` наблюдаются пустые блоки и слитие текста. Причина — `QTextCursor::insertBlock()` вставляет блок **после** текущей позиции и оставляет курсор в новом блоке; при позиционировании в начало первого блока это разрывает первый блок на «огрызок» и остаток, и текст может уходить не в тот блок. `BlockInspector` нужен именно для того, чтобы увидеть реальную структуру после вставки и точечно исправить эту ветку, не разрастаясь кодом.

**Undo/redo.** `setUserData` не участвует в undo-стеке. Требует решения (перестройка `m_sections` по `contentsChanged` или собственный `QUndoStack`).

**Производительность.** `firstBlockOfSection`/`lastBlockOfSection` линейны по документу. При большом числе секций стоит кэшировать `QHash<int, QTextBlock>` first/last. Пока не сделано — замерять и оптимизировать по необходимости.

**`sectionAt(QPoint)`** — заглушка. Реализация: `cursorForPosition(pos)` → `block()` → `sectionIdForBlock()` → `sectionById()`.

**Смещение линий.** Если `blockTopInViewport` даёт сдвиг, переключиться на `cursorRect`-вариант.

**Сохранение/загрузка.** Следующий крупный шаг: обход `m_sections`, `sectionText(i)` (или `sectionCursor(i).selection().toHtml()` для rich text) → запись в источники по `externalData`/`roles`; загрузка — `clearSections()` + `addSection(text)` + привязка данных. Пустые секции сохраняются как пустые (по требованию — решение за программистом).

---

## 10. Структура файлов

```
multisource/
  multisource.pro
  main.cpp
  mainwindow.h / .cpp
  core/
    QTextSectionItem.h
    QTextSectionBlockData.h
    AreaManager.h / .cpp
  widgets/
    MultiSourceTextWidget.h
    RichMultiSourceWidget.h
    PlainMultiSourceWidget.h
    BlockInspector.h / .cpp
```

Зависимости направлены строго от виджетов к ядру: `AreaManager`, `QTextSectionItem`, `QTextSectionBlockData` не включают ничего из `widgets/` и из `QTextEdit`/`QPlainTextEdit` — только `QTextDocument`, `QTextCursor`, `QTextBlock`. Это гарантирует, что ядро можно тестировать без GUI и использовать с любым виджетом.
