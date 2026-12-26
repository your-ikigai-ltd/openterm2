// The settings window with Qt, in the layout of iTerm2's: a toolbar of pages, and tabs on the edge of a frame. The core
// describes what is in it, and this makes a widget for each line. It needs `core` and `held`.
#pragma once
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QStringListModel>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

enum { Kind, Name, Value, On, Text, More, About, Fields };

// One line of the description, and what shows it.
struct Item {
	QStringList fields;
	QPointer<QWidget> widget, other; // The control, and a second one: a check box, the second well of a pair, or a number.
	QPointer<QWidget> row;           // What is dull when this can't be used.
	QPointer<QLabel> label;
	int line = 0, page = 0, tab = 0; // Its row in a table, and where it is.
	bool is(const char *kind) const { return fields[Kind] == QLatin1String(kind); }
};
using It = std::shared_ptr<Item>;

// A table of shortcuts, where Space and Return do what a click does.
class KeyTable : public QTableWidget {
public:
	std::function<void(int)> start;
	KeyTable() : QTableWidget(0, 2) {}
protected:
	void keyPressEvent(QKeyEvent *event) override {
		bool isIt = event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
		if (start && isIt) start(currentRow());
		else QTableWidget::keyPressEvent(event);
	}
};

class SettingsWindow : public QWidget {
public:
	static inline QPointer<SettingsWindow> open;

	static void present() {
		if (!open) {
			open = new SettingsWindow;
			open->refresh();
		}
		open->show();
		open->raise();
		open->activateWindow();
	}

	// Later, and once for many changes.
	static void changed() {
		if (!open || open->isWaiting) return;
		open->isWaiting = true;
		QTimer::singleShot(0, open, [] { open->refresh(); });
	}

	SettingsWindow() {
		setAttribute(Qt::WA_DeleteOnClose);
		setWindowTitle("Settings");
		resize(1010, 750);
		auto *whole = new QVBoxLayout(this), *side = whole;
		auto *bar = new QHBoxLayout;
		tools = new QHBoxLayout;
		tools->setSpacing(4);
		bar->addLayout(tools);
		bar->addStretch();
		search = new QLineEdit;
		search->setPlaceholderText("Search");
		search->setClearButtonEnabled(true);
		search->setFixedWidth(230);
		auto *completer = new QCompleter(words = new QStringListModel(this), this);
		completer->setFilterMode(Qt::MatchContains);
		completer->setCaseSensitivity(Qt::CaseInsensitive);
		completer->setMaxVisibleItems(10);
		search->setCompleter(completer);
		QObject::connect(completer, qOverload<const QString &>(&QCompleter::activated), this, [this](const QString &text) {
			for (const It &it : items) if (words_of(*it) == text) return goTo(*it);
		});
		QObject::connect(search, &QLineEdit::returnPressed, this, [this] { find(search->text()); });
		bar->addWidget(search);
		side->addLayout(bar);
		pages = new QStackedWidget;
		whole->addWidget(pages, 1);
	}

protected:
	void keyPressEvent(QKeyEvent *event) override {
		if (event->key() == Qt::Key_Escape || (event->key() == Qt::Key_W && event->modifiers() == Qt::ControlModifier)) close();
		else QWidget::keyPressEvent(event);
	}

	// Icons are in the text's colour, and that may have changed.
	void changeEvent(QEvent *event) override {
		if (event->type() == QEvent::PaletteChange) shape.clear(), changed();
		QWidget::changeEvent(event);
	}

	// While a shortcut waits for a key, that comes here first.
	bool eventFilter(QObject *on, QEvent *event) override {
		if (!recording) return QWidget::eventFilter(on, event);
		if (event->type() == QEvent::ShortcutOverride) return event->accept(), true;
		if (event->type() == QEvent::MouseButtonPress) return record(nullptr), false;
		if (event->type() != QEvent::KeyPress) return QWidget::eventFilter(on, event);
		auto *key = static_cast<QKeyEvent *>(event);
		uint32_t sym = key->nativeVirtualKey(), bits = held(key->modifiers());
		if (sym >= 0xffe1 && sym <= 0xffee) return true;
		if (key->key() >= 0x20 && key->key() < 0x7f && (sym > 0x7e || sym == 0)) sym = QChar(key->key()).toLower().unicode();
		It item = recording;
		if (!bits && key->key() == Qt::Key_Escape) return record(nullptr), true;
		char *text = !bits && key->key() == Qt::Key_Backspace ? nullptr : ot_shortcut(sym, bits);
		if (text && !*text) {
			QApplication::beep();
		} else {
			record(nullptr);
			ot_set(core, item->fields[Name].toUtf8(), text ? text : "none");
		}
		if (text) ot_free(text);
		return true;
	}

private:
	QHBoxLayout *tools;
	QLineEdit *search;
	QStringListModel *words;
	QStackedWidget *pages;
	std::vector<It> items;
	std::vector<QToolButton *> buttons;
	std::vector<QTabWidget *> tabs; // For each page, if it has any.
	QString shape;                  // The description without its values. The widgets stay while this does.
	bool isFilling = false, isWaiting = false;
	It recording;

	void change(const QString &name, const QString &value) {
		if (!isFilling) ot_set(core, name.toUtf8(), value.toUtf8());
	}

	// ---- Widgets ----

	static QVector<QPair<QString, QString>> options(const QString &text) {
		QVector<QPair<QString, QString>> all;
		for (const QString &part : text.split('|')) all.append({part.section('=', 0, 0), part.section('=', 1)});
		return all;
	}

	static void setWell(QPushButton *well, const QString &value) {
		if (well->property("color") == value) return;
		well->setProperty("color", value);
		QPixmap picture(46, 16);
		picture.fill(QColor(value));
		QPainter painter(&picture);
		painter.setPen(QColor(128, 128, 128, 90));
		painter.drawRect(0, 0, 45, 15);
		well->setIcon(picture);
	}

	QPushButton *newWell(const QString &name, const QString &label) {
		auto *well = new QPushButton;
		well->setIconSize({46, 16});
		well->setFixedWidth(60);
		well->setAccessibleName(label);
		QObject::connect(well, &QPushButton::clicked, this, [this, well, name] {
			QColor color = QColorDialog::getColor(QColor(well->property("color").toString()), this);
			if (color.isValid()) change(name, color.name());
		});
		return well;
	}

	void takeText(const It &item, QLineEdit *entry) {
		QObject::connect(entry, &QLineEdit::editingFinished, this, [this, item, entry] {
			if (entry->text() != item->fields[Value]) change(item->fields[Name], entry->text());
		});
	}

	void askFile(const QString &name, QChar sign) {
		QString filter = "Colors (*.itermcolors *.conf);;All files (*)";
		QString path = sign == '<' ? QFileDialog::getOpenFileName(this, "Import Colors", {}, filter) :
			QFileDialog::getSaveFileName(this, "Export Colors", "Colors.itermcolors", filter);
		if (!path.isEmpty()) ot_set(core, name.toUtf8(), QString(sign + path).toUtf8());
	}

	// Makes an item's control. A label before it is for the caller to add.
	QWidget *make(const It &item) {
		const QStringList &fields = item->fields;
		QString name = fields[Name], text = fields[Text], more = fields[More];
		QWidget *whole = nullptr;
		auto beside = [&](std::initializer_list<QWidget *> parts) {
			auto *box = new QWidget;
			auto *line = new QHBoxLayout(box);
			line->setContentsMargins(0, 0, 0, 0);
			for (QWidget *it : parts) if (it) line->addWidget(it);
			line->addStretch();
			return box;
		};
		if (item->is("check")) {
			auto *check = new QCheckBox(text);
			QObject::connect(check, &QCheckBox::toggled, this, [this, item](bool on) { change(item->fields[Name], on ? "yes" : "no"); });
			whole = item->widget = check;
		} else if (item->is("title") || item->is("note")) {
			auto *label = new QLabel(text);
			label->setTextFormat(Qt::PlainText);
			label->setWordWrap(item->is("note"));
			if (item->is("title")) {
				QFont font = label->font();
				font.setBold(true);
				label->setFont(font);
			} else {
				label->setForegroundRole(QPalette::PlaceholderText);
			}
			whole = item->widget = label;
		} else if (item->is("radio")) {
			auto *box = new QWidget;
			auto *group = new QButtonGroup(box);
			auto *line = new QBoxLayout(more.size() < 52 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom, box);
			line->setContentsMargins(0, 0, 0, 0);
			for (const auto &[value, label] : options(more)) {
				auto *radio = new QRadioButton(label);
				radio->setProperty("value", value);
				group->addButton(radio);
				line->addWidget(radio);
				QObject::connect(radio, &QRadioButton::toggled, this, [this, item, value = value](bool on) { if (on) change(item->fields[Name], value); });
			}
			line->addStretch();
			whole = item->widget = box;
		} else if (item->is("choice")) {
			auto *choice = new QComboBox;
			for (const auto &[value, label] : options(more)) choice->addItem(label, value);
			QObject::connect(choice, &QComboBox::activated, this, [this, item, choice](int at) { change(item->fields[Name], choice->itemData(at).toString()); });
			item->widget = choice;
			whole = beside({choice});
		} else if (item->is("number")) {
			auto *number = new QDoubleSpinBox;
			number->setDecimals(name == "size" ? 1 : 0);
			number->setRange(more.section('|', 0, 0).toDouble(), more.section('|', 1, 1).toDouble());
			number->setKeyboardTracking(false);
			QObject::connect(number, &QDoubleSpinBox::valueChanged, this, [this, item](double value) {
				change(item->fields[Name], value == std::floor(value) ? QString::number(value, 'f', 0) : QString::number(value, 'f', 1));
			});
			item->widget = number;
			whole = beside({number, new QLabel(more.section('|', 2, 2))});
		} else if (item->is("slider")) {
			auto *slider = new QSlider(Qt::Horizontal);
			slider->setRange(more.section('|', 0, 0).toInt(), more.section('|', 1, 1).toInt());
			slider->setFixedWidth(200);
			QString from = more.section('|', 2, 2), to = more.section('|', 3, 3);
			auto *end = new QLabel(to);
			if (to == "%") item->other = end;
			QObject::connect(slider, &QSlider::valueChanged, this, [this, item](int value) { change(item->fields[Name], QString::number(value)); });
			item->widget = slider;
			whole = beside({from.isEmpty() ? nullptr : new QLabel(from), slider, end});
		} else if (item->is("text") || item->is("folder") || item->is("ask")) {
			auto *box = new QWidget;
			auto *line = new QHBoxLayout(box);
			line->setContentsMargins(0, 0, 0, 0);
			auto *entry = new QLineEdit;
			entry->setPlaceholderText(more.section('|', 0, 0));
			line->addWidget(entry, 1);
			item->widget = entry;
			if (!item->is("ask")) takeText(item, entry);
			if (item->is("ask")) {
				auto *button = new QPushButton(more.section('|', 1));
				auto use = [this, item, entry] {
					QString text = entry->text();
					entry->clear();
					if (!text.isEmpty()) change(item->fields[Name], text);
				};
				QObject::connect(button, &QPushButton::clicked, this, use);
				QObject::connect(entry, &QLineEdit::returnPressed, this, use);
				line->addWidget(button);
			} else if (item->is("folder")) {
				auto *button = new QPushButton("Choose…");
				QObject::connect(button, &QPushButton::clicked, this, [this, item] {
					QString path = QFileDialog::getExistingDirectory(this);
					if (!path.isEmpty()) change(item->fields[Name], path);
				});
				line->addWidget(button);
			}
			whole = box;
		} else if (item->is("color")) {
			item->widget = newWell(name, text);
			whole = beside({item->widget});
		} else if (item->is("maybe")) {
			auto *well = newWell(name, text);
			auto *check = new QCheckBox;
			check->setAccessibleName(text);
			QObject::connect(check, &QCheckBox::toggled, this, [this, item, well](bool on) {
				well->setEnabled(on);
				change(item->fields[Name], on ? well->property("color").toString() : QString());
			});
			well->setEnabled(false);
			item->widget = well, item->other = check;
			whole = beside({well, check});
		} else if (item->is("pair")) {
			item->widget = newWell(name.section(',', 0, 0), text), item->other = newWell(name.section(',', 1), text);
			whole = beside({item->widget, item->other});
		} else if (item->is("heads")) {
			auto *first = new QLabel(more.section('|', 0, 0)), *second = new QLabel(more.section('|', 1));
			for (QLabel *it : {first, second}) it->setFixedWidth(60), it->setAlignment(Qt::AlignCenter), it->setForegroundRole(QPalette::PlaceholderText);
			whole = beside({first, second});
		} else if (item->is("button")) {
			auto *button = new QPushButton(text);
			if (text.size() == 1) button->setFixedWidth(34);
			button->setAutoDefault(false);
			QObject::connect(button, &QPushButton::clicked, this, [this, item] { change(item->fields[Name], item->fields[Value]); });
			whole = item->widget = button;
		} else if (item->is("menu")) {
			auto *button = new QPushButton(text);
			auto *menu = new QMenu(button);
			button->setAutoDefault(false);
			for (const auto &[value, label] : options(more)) {
				if (value == "-") {
					menu->addSeparator();
					continue;
				}
				QObject::connect(menu->addAction(label), &QAction::triggered, this, [this, name, value = value] {
					if (value == "<" || value == ">") askFile(name, value[0]);
					else change(name, value);
				});
			}
			button->setMenu(menu);
			whole = item->widget = button;
		} else if (item->is("list")) {
			auto *list = new QListWidget;
			for (const auto &[value, label] : options(more)) {
				if (value.isEmpty()) continue;
				auto *row = new QListWidgetItem(label, list);
				row->setData(Qt::UserRole, value);
			}
			list->setAccessibleName(text);
			QObject::connect(list, &QListWidget::currentItemChanged, this, [this, item](QListWidgetItem *row) {
				if (row) change(item->fields[Name], row->data(Qt::UserRole).toString());
			});
			whole = item->widget = list;
		}
		if (whole && !fields[About].isEmpty()) whole->setToolTip(fields[About]);
		return whole;
	}

	// Shortcuts and plain settings are in tables.
	QTableWidget *newTable(bool isKeys) {
		auto *table = new KeyTable;
		table->setHorizontalHeaderLabels({isKeys ? "Key Combination" : "Setting", isKeys ? "Action" : "Value"});
		table->horizontalHeader()->setStretchLastSection(true);
		table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		table->verticalHeader()->hide();
		table->setColumnWidth(0, 230);
		table->setSelectionBehavior(QAbstractItemView::SelectRows);
		table->setSelectionMode(QAbstractItemView::SingleSelection);
		table->setMinimumHeight(320);
		auto itemOf = [this, table](int row) -> It {
			for (const It &it : items) if (it->widget == table && it->line == row) return it;
			return nullptr;
		};
		if (isKeys) {
			table->setEditTriggers(QAbstractItemView::NoEditTriggers);
			table->start = [this, itemOf](int row) { if (It item = itemOf(row)) record(recording == item ? nullptr : item); };
			QObject::connect(table, &QTableWidget::cellClicked, this, [table](int row, int) { table->start(row); });
		} else {
			table->setEditTriggers(QAbstractItemView::AllEditTriggers);
			QObject::connect(table, &QTableWidget::itemChanged, this, [this, itemOf](QTableWidgetItem *cell) {
				if (It item = cell->column() == 1 ? itemOf(cell->row()) : nullptr) change(item->fields[Name], cell->text());
			});
		}
		return table;
	}

	void record(const It &item) {
		It before = recording;
		recording = item;
		qApp->removeEventFilter(this);
		if (item) qApp->installEventFilter(this);
		for (const It &it : {before, item}) if (it) fill(*it);
	}

	// ---- Values ----

	void fill(Item &item) {
		if (!item.widget) return;
		const QString &value = item.fields[Value];
		bool isOn = item.fields[On] == "1";
		if (item.row) item.row->setEnabled(isOn);
		if (item.label) item.label->setEnabled(isOn);
		QWidget *widget = item.widget;
		if (item.is("check")) {
			static_cast<QCheckBox *>(widget)->setChecked(value == "yes");
		} else if (item.is("radio")) {
			for (auto *it : widget->findChildren<QRadioButton *>()) if (it->property("value") == value) it->setChecked(true);
		} else if (item.is("choice")) {
			auto *choice = static_cast<QComboBox *>(widget);
			choice->setCurrentIndex(choice->findData(value));
		} else if (item.is("number")) {
			static_cast<QDoubleSpinBox *>(widget)->setValue(value.toDouble());
		} else if (item.is("slider")) {
			static_cast<QSlider *>(widget)->setValue(qRound(value.toDouble()));
			if (item.other) static_cast<QLabel *>(item.other.data())->setText(value + " %");
		} else if (item.is("text") || item.is("folder")) {
			// What somebody is typing stays.
			auto *entry = static_cast<QLineEdit *>(widget);
			if (!entry->hasFocus() || !entry->isModified()) entry->setText(value);
		} else if (item.is("color") || item.is("maybe")) {
			setWell(static_cast<QPushButton *>(widget), value);
			if (item.other) static_cast<QCheckBox *>(item.other.data())->setChecked(item.fields[More] == "1");
		} else if (item.is("pair")) {
			setWell(static_cast<QPushButton *>(widget), value.section(',', 0, 0));
			setWell(static_cast<QPushButton *>(item.other.data()), value.section(',', 1));
		} else if (item.is("key")) {
			bool isRecording = recording && recording.get() == &item;
			static_cast<QTableWidget *>(widget)->item(item.line, 0)->setText(isRecording ? "Press a key…" : value.isEmpty() ? "—" : value);
		} else if (item.is("raw")) {
			static_cast<QTableWidget *>(widget)->item(item.line, 1)->setText(value);
		} else if (item.is("list")) {
			auto *list = static_cast<QListWidget *>(widget);
			for (int it = 0; it < list->count(); it++) if (list->item(it)->data(Qt::UserRole) == value) list->setCurrentRow(it);
		} else if (item.is("title") || item.is("note")) {
			static_cast<QLabel *>(widget)->setText(item.fields[Text]);
		}
	}

	// ---- Pages ----

	// Puts the items from `at` on into a layout, until the next tab or page. Returns where it stopped.
	size_t makeForm(QVBoxLayout *box, size_t at, int page, int tab) {
		QGridLayout *grid = nullptr;
		QHBoxLayout *columns = nullptr, *line = nullptr;
		QTableWidget *table = nullptr;
		int row = 0;
		bool isTall = false;
		auto newGrid = [&](QLayout *into) {
			grid = new QGridLayout, row = 0;
			grid->setHorizontalSpacing(12);
			grid->setVerticalSpacing(8);
			grid->setColumnStretch(1, 1);
			if (into == columns && columns) columns->addLayout(grid), columns->setAlignment(grid, Qt::AlignTop);
			else box->addLayout(grid);
		};
		newGrid(nullptr);
		for (; at < items.size(); at++) {
			const It &item = items[at];
			item->page = page, item->tab = tab;
			if (item->is("page") || item->is("tab") || item->is("main")) break;
			if (item->is("column")) {
				if (!columns) box->addLayout(columns = new QHBoxLayout), columns->setSpacing(26);
				newGrid(columns);
				continue;
			}
			if (item->is("end")) {
				columns->addStretch();
				columns = nullptr;
				newGrid(nullptr);
				continue;
			}
			bool isPlain = item->is("raw") || (table && item->is("title"));
			if (item->is("key") || isPlain) {
				if (!table) {
					grid->addWidget(table = newTable(item->is("key")), row++, 0, 1, 2);
					// A few shortcuts among other settings take only the room that they need.
					size_t end = at;
					while (end < items.size() && items[end]->is("key")) end++;
					if (int count = int(end - at); item->is("key") && count < 4) {
						table->horizontalHeader()->hide();
						table->setMinimumHeight(0);
						table->setFixedHeight(count * table->verticalHeader()->defaultSectionSize() + 2 * table->frameWidth());
						table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
					} else {
						grid->setRowStretch(row - 1, 1);
						isTall = true;
					}
				}
				int number = table->rowCount();
				table->insertRow(number);
				item->line = number;
				auto *first = new QTableWidgetItem(item->is("raw") ? item->fields[Name] : item->fields[Text]), *second = new QTableWidgetItem(item->fields[Text]);
				if (item->is("title")) {
					QFont font = first->font();
					font.setBold(true);
					first->setFont(font);
					first->setFlags(Qt::ItemIsEnabled), second->setText({}), second->setFlags(Qt::ItemIsEnabled);
				} else {
					item->widget = table;
				}
				if (item->is("raw")) first->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable), second->setText({});
				table->setItem(number, 0, first);
				table->setItem(number, 1, second);
				continue;
			}
			table = nullptr;
			QWidget *control = make(item);
			if (!control) continue;
			item->row = control;
			if (item->is("button") || item->is("menu")) {
				// Buttons are beside each other.
				if (!line) {
					line = new QHBoxLayout;
					line->setSpacing(6);
					grid->addLayout(line, row++, 0, 1, 2);
					line->addStretch();
				}
				line->insertWidget(line->count() - 1, control);
				continue;
			}
			line = nullptr;
			if (item->is("title") && row > 0) grid->setRowMinimumHeight(row++, 6);
			bool hasLabel = !item->fields[Text].isEmpty() && !item->is("check") && !item->is("title") && !item->is("note");
			if (item->is("list")) {
				auto *head = new QLabel(item->fields[Text]);
				grid->addWidget(head, row++, 0, 1, 2);
				grid->addWidget(control, row, 0, 1, 2);
				grid->setRowStretch(row++, 1);
				isTall = true;
			} else if (hasLabel) {
				item->label = new QLabel(item->fields[Text]);
				grid->addWidget(item->label, row, 0);
				grid->addWidget(control, row++, 1);
			} else if (item->is("heads")) {
				grid->addWidget(control, row++, 1);
			} else {
				if (item->is("folder") || item->is("text")) control->setContentsMargins(26, 0, 0, 0);
				grid->addWidget(control, row++, 0, 1, 2);
			}
		}
		if (!isTall) box->addStretch();
		return at;
	}

	QWidget *newPage(QVBoxLayout **box) {
		auto *area = new QScrollArea;
		auto *inside = new QWidget;
		*box = new QVBoxLayout(inside);
		(*box)->setContentsMargins(22, 16, 22, 16);
		(*box)->setSpacing(14);
		area->setWidget(inside);
		area->setWidgetResizable(true);
		area->setFrameShape(QFrame::NoFrame);
		area->viewport()->setAutoFillBackground(false);
		inside->setAutoFillBackground(false);
		return area;
	}

	QIcon iconOf(const QString &name) const {
		QIcon icon;
		for (QIcon::State state : {QIcon::Off, QIcon::On}) {
			double scale = devicePixelRatioF();
			int side = int(std::ceil(26 * scale));
			QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
			QColor color = palette().color(state == QIcon::On ? QPalette::Highlight : QPalette::WindowText);
			ot_icon(name.toUtf8(), side, color.rgb() | 0xff000000u, reinterpret_cast<uint32_t *>(image.bits()));
			image.setDevicePixelRatio(scale);
			icon.addPixmap(QPixmap::fromImage(image), QIcon::Normal, state);
		}
		return icon;
	}

	// The tabs stand on the frame's upper edge, side by side in the middle.
	QString tabStyle() const {
		QColor text = palette().color(QPalette::WindowText), ground = palette().color(QPalette::Window);
		auto mix = [&](double share) {
			return QColor::fromRgbF(ground.redF() + (text.redF() - ground.redF()) * share, ground.greenF() + (text.greenF() - ground.greenF()) * share,
				ground.blueF() + (text.blueF() - ground.blueF()) * share).name();
		};
		return QString("QTabWidget::pane { border: 1px solid %1; border-radius: 8px; background: %2; position: absolute; top: -15px; padding-top: 14px; }"
			"QTabWidget::tab-bar { alignment: center; }"
			"QTabBar::tab { background: %3; color: palette(window-text); padding: 6px 16px; }"
			"QTabBar::tab:hover { background: %4; }"
			"QTabBar::tab:selected { background: palette(highlight); color: palette(highlighted-text); }"
			"QTabBar::tab:first { border-top-left-radius: 7px; border-bottom-left-radius: 7px; }"
			"QTabBar::tab:last { border-top-right-radius: 7px; border-bottom-right-radius: 7px; }"
			"QTabBar::tab:only-one { border-radius: 7px; }").arg(mix(0.2), mix(0.035), mix(0.13), mix(0.2));
	}

	// Makes all pages again, and shows the page and the tabs that were there.
	void build() {
		int oldPage = std::max(pages->currentIndex(), 0);
		std::vector<int> oldTabs;
		for (QTabWidget *it : tabs) oldTabs.push_back(it ? it->currentIndex() : 0);
		if (recording) record(nullptr);
		for (QToolButton *it : buttons) it->hide(), it->deleteLater();
		buttons.clear(), tabs.clear();
		while (pages->count()) {
			QWidget *old = pages->widget(0);
			pages->removeWidget(old);
			old->deleteLater();
		}
		QStringList all;
		int page = -1;
		for (size_t at = 0; at < items.size();) {
			const It &item = items[at];
			item->page = ++page;
			auto *button = new QToolButton;
			button->setText(item->fields[Text]);
			button->setIcon(iconOf(item->fields[Name]));
			button->setIconSize({26, 26});
			button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
			button->setCheckable(true);
			button->setAutoExclusive(true);
			button->setAutoRaise(true);
			button->setMinimumWidth(76);
			QObject::connect(button, &QToolButton::toggled, this, [this, page](bool on) { if (on) record(nullptr), pages->setCurrentIndex(page); });
			tools->addWidget(button);
			buttons.push_back(button);
			auto *whole = new QWidget;
			auto *line = new QHBoxLayout(whole);
			line->setSpacing(14);
			at++;
			if (at < items.size() && items[at]->is("side")) {
				auto *side = new QWidget;
				side->setFixedWidth(250);
				auto *box = new QVBoxLayout(side);
				box->setContentsMargins(0, 10, 0, 0);
				at = makeForm(box, at + 1, page, 0) + 1;
				line->addWidget(side);
			}
			QTabWidget *stack = nullptr;
			QVBoxLayout *box;
			if (at < items.size() && items[at]->is("tab")) {
				stack = new QTabWidget;
				stack->setStyleSheet(tabStyle());
				for (int tab = 0; at < items.size() && items[at]->is("tab"); tab++) {
					items[at]->page = page, items[at]->tab = tab;
					QString title = items[at]->fields[Text];
					QWidget *form = newPage(&box);
					at = makeForm(box, at + 1, page, tab);
					stack->addTab(form, title);
				}
				if (page < int(oldTabs.size())) stack->setCurrentIndex(oldTabs[page]);
				line->addWidget(stack, 1);
			} else {
				QWidget *form = newPage(&box);
				at = makeForm(box, at, page, 0);
				line->addWidget(form, 1);
			}
			tabs.push_back(stack);
			pages->addWidget(whole);
		}
		for (const It &it : items) if (isWanted(*it)) all.append(words_of(*it));
		words->setStringList(all);
		if (!buttons.empty()) buttons[std::min(size_t(oldPage), buttons.size() - 1)]->setChecked(true), pages->setCurrentIndex(oldPage);
	}

	void refresh() {
		isWaiting = false;
		char *text = ot_settings(core);
		std::vector<It> fresh;
		QString now;
		for (const QString &line : QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts)) {
			auto item = std::make_shared<Item>();
			item->fields = line.split('\t');
			if (item->fields.size() != Fields) continue;
			bool isText = item->is("title") || item->is("note"), isColor = item->is("color") || item->is("maybe");
			now += item->fields[Kind] + '\t' + item->fields[Name] + '\t' + (isText ? QString() : item->fields[Text]) + '\t' + (isColor ? QString() : item->fields[More]) + '\n';
			fresh.push_back(item);
		}
		ot_free(text);
		isFilling = true;
		if (now == shape) {
			for (size_t it = 0; it < items.size(); it++) items[it]->fields = fresh[it]->fields;
		} else {
			QString name;
			for (const It &it : items) if (it->widget && focusWidget() && (focusWidget() == it->widget || it->widget->isAncestorOf(focusWidget()))) name = it->fields[Name];
			items = std::move(fresh);
			shape = now;
			build();
			// The control with the keyboard gets it again, if it is still there.
			for (const It &it : items) if (!name.isEmpty() && it->widget && it->fields[Name] == name && !it->is("raw")) it->widget->setFocus();
		}
		for (const It &it : items) fill(*it);
		isFilling = false;
	}

	// ---- Searching ----

	static bool isWanted(const Item &item) {
		return item.widget && !item.is("title") && !item.is("note") && !item.is("raw") && !item.fields[Text].isEmpty();
	}

	QString words_of(const Item &item) const {
		QString place = size_t(item.page) < buttons.size() ? buttons[item.page]->text() : QString();
		if (size_t(item.page) < tabs.size() && tabs[item.page]) place += " › " + tabs[item.page]->tabText(item.tab);
		return item.fields[Text] + "  (" + place + ")";
	}

	void find(const QString &wanted) {
		if (wanted.isEmpty()) return;
		// What is called just that, and then what has the words in it.
		for (int round = 0; round < 3; round++) {
			for (const It &it : items) {
				if (!isWanted(*it)) continue;
				QString name = it->fields[Text];
				bool isExact = name.startsWith(wanted, Qt::CaseInsensitive) && name.size() <= wanted.size() + 1;
				bool isIt = round == 0 ? isExact : (round == 1 ? name : words_of(*it) + it->fields[More] + it->fields[About]).contains(wanted, Qt::CaseInsensitive);
				if (isIt) return goTo(*it);
			}
		}
	}

	void goTo(const Item &item) {
		buttons[item.page]->setChecked(true);
		if (tabs[item.page]) tabs[item.page]->setCurrentIndex(item.tab);
		if (item.is("key")) {
			static_cast<QTableWidget *>(item.widget.data())->selectRow(item.line);
			static_cast<QTableWidget *>(item.widget.data())->setCurrentCell(item.line, 0);
		}
		item.widget->setFocus(Qt::TabFocusReason);
	}
};
