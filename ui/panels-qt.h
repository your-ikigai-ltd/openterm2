// Panels with Qt: everything beside the terminals that isn't the settings window. The core describes each in lines, and this
// makes widgets of them. shim/openterm2.h has the kinds. ui/panels-gtk.h does the same with GTK.
#pragma once
#include <QDialog>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSpinBox>
#include <QStyle>
#include <QTextBrowser>

#include "settings-qt.h"

class Window;
static QWidget *panelPlace(uint64_t window, const QString &kind); // What a panel lies over or stands beside.
static void takeFocus(uint64_t window);

// What a row of a list says about itself: "dot=#ff0000|depth=1".
static QString markOf(const QString &marks, const char *name) {
	for (const QString &mark : marks.split('|')) if (mark.startsWith(QLatin1String(name) + '=')) return mark.mid(int(strlen(name)) + 1);
	return QString();
}

class Panel : public QObject {
public:
	static inline QHash<uint64_t, Panel *> all;

	static void changed(uint64_t id, uint64_t window) {
		Panel *&panel = all[id];
		if (!panel) panel = new Panel(id, window);
		// Later, since this may come from a widget that would be made anew.
		panel->later.start(0);
	}
	static void gone(uint64_t id) { if (Panel *panel = all.take(id)) panel->close(); }
	static void windowGone(uint64_t window) {
		for (uint64_t id : all.keys()) if (all[id]->window == window && all[id]->kind != "window") gone(id);
	}

private:
	struct Part {
		QStringList fields;
		std::vector<QStringList> rows;
		QWidget *widget = nullptr;
		QCheckBox *other = nullptr;
		bool is(const char *kind) const { return fields[Kind] == QLatin1String(kind); }
	};

	uint64_t id, window;
	QString kind, shape;
	QPointer<QWidget> holder;
	QWidget *body = nullptr;
	std::vector<std::shared_ptr<Part>> parts;
	QTimer later;
	QRect place;
	QPoint grip;
	bool isFilling = false, isClosing = false;

	Panel(uint64_t id, uint64_t window) : id(id), window(window) {
		later.setSingleShot(true);
		connect(&later, &QTimer::timeout, this, [this] { refresh(); });
	}

	void tell(const QString &name, const QString &value) {
		if (!isFilling && !isClosing) ot_panel_set(core, id, name.toUtf8().constData(), value.toUtf8().constData());
	}

	void close() {
		isClosing = true;
		bool hadKeyboard = holder && holder->isAncestorOf(QApplication::focusWidget());
		if (holder) holder->hide(), holder->deleteLater();
		if (hadKeyboard || kind == "sheet") takeFocus(window);
		deleteLater();
	}

	// ---- Keys that work wherever the keyboard is in a panel, and dragging it by its head ----

	QListWidget *list() const {
		for (auto &part : parts) if (part->is("rows")) return static_cast<QListWidget *>(part->widget);
		return nullptr;
	}

	bool eventFilter(QObject *on, QEvent *event) override {
		if (event->type() == QEvent::Close && on == holder) {
			event->ignore();
			tell("!close", "");
			return true;
		}
		if (on->objectName() == "ot-head" && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease)) {
			QPoint at = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
			if (event->type() == QEvent::MouseButtonPress) grip = at - holder->pos();
			else holder->move((at - grip).x() < 0 ? 0 : (at - grip).x(), (at - grip).y() < 0 ? 0 : (at - grip).y());
			if (event->type() == QEvent::MouseButtonRelease) tell("!place", QString("%1,%2,%3,%4").arg(holder->x()).arg(holder->y()).arg(place.width()).arg(place.height()));
			return true;
		}
		if (event->type() != QEvent::KeyPress) return false;
		auto *key = static_cast<QKeyEvent *>(event);
		bool isReturn = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter, isShift = key->modifiers() & Qt::ShiftModifier;
		if (key->key() == Qt::Key_Escape) {
			tell("!close", "");
			return true;
		}
		for (auto &part : parts) {
			if (part->widget != on) continue;
			if (part->is("search")) {
				if (isReturn) {
					tell(part->fields[Name] + '!', isShift ? "shift" : "");
					return true;
				}
				if (key->key() == Qt::Key_Tab) {
					tell("tab", "");
					return true;
				}
				QListWidget *rows = list();
				int step = key->key() == Qt::Key_Down ? 1 : key->key() == Qt::Key_Up ? -1 : 0;
				if (rows && step) {
					// Headings can't be chosen, so it goes over them.
					int at = rows->currentRow() + step;
					while (at >= 0 && at < rows->count() && !(rows->item(at)->flags() & Qt::ItemIsSelectable)) at += step;
					if (at >= 0 && at < rows->count()) rows->setCurrentRow(at);
					return true;
				}
			}
			if (part->is("area") && isReturn) {
				// In a chat, Return sends the text, and with Shift it is only a line. Elsewhere it is the other way around.
				bool isChat = part->fields[More].startsWith("Write to"), isHeld = key->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
				if (isChat ? !isShift : isHeld) {
					tell(part->fields[Name] + '!', static_cast<QPlainTextEdit *>(part->widget)->toPlainText());
					return true;
				}
			}
		}
		return false;
	}

	void showOptions(const std::shared_ptr<Part> &part, const QString &key, const QPoint &at) {
		QMenu menu;
		for (const QString &option : part->fields[More].split('|', Qt::SkipEmptyParts)) {
			QString value = option.section('=', 0, 0), label = option.section('=', 1);
			if (value == "-") menu.addSeparator();
			else menu.addAction(label)->setData(value);
		}
		if (menu.isEmpty()) return;
		if (QAction *chosen = menu.exec(at)) tell(key.isNull() ? part->fields[Name] : part->fields[Name] + ':' + chosen->data().toString(), key.isNull() ? chosen->data().toString() : key);
	}

	// ---- Widgets ----

	static QLabel *newLabel(const QString &text, bool isBold = false, bool isFaint = false) {
		auto *label = new QLabel(QString(text).replace(QChar(0x1e), '\n'));
		label->setTextFormat(Qt::PlainText);
		QFont font = label->font();
		font.setBold(isBold);
		label->setFont(font);
		label->setEnabled(!isFaint);
		return label;
	}

	static QIcon iconOf(const QString &name, const QPalette &colors) {
		if (!name.startsWith("ot-")) {
			QIcon icon = QIcon::fromTheme(name, QIcon::fromTheme(QString(name).remove("-symbolic")));
			if (!icon.isNull()) return icon;
			// Without an icon theme, Qt's own style still has the usual ones.
			static const std::pair<const char *, QStyle::StandardPixmap> usual[] = {
				{"go-up", QStyle::SP_ArrowUp}, {"go-down", QStyle::SP_ArrowDown}, {"go-previous", QStyle::SP_ArrowLeft}, {"go-next", QStyle::SP_ArrowRight},
				{"window-close", QStyle::SP_TitleBarCloseButton}, {"view-refresh", QStyle::SP_BrowserReload}, {"media-playback-start", QStyle::SP_MediaPlay},
				{"media-playback-pause", QStyle::SP_MediaPause}, {"folder", QStyle::SP_DirIcon}, {"edit-delete", QStyle::SP_TrashIcon},
			};
			for (auto &[start, pixmap] : usual) if (name.startsWith(QLatin1String(start))) return QApplication::style()->standardIcon(pixmap);
			return icon;
		}
		QImage image(32, 32, QImage::Format_ARGB32_Premultiplied);
		ot_icon(name.mid(3).toUtf8().constData(), 32, colors.color(QPalette::ButtonText).rgb() | 0xff000000u, reinterpret_cast<uint32_t *>(image.bits()));
		return QIcon(QPixmap::fromImage(image));
	}

	QWidget *make(const std::shared_ptr<Part> &part, QString &label) {
		const QStringList &fields = part->fields;
		QString text = fields[Text], name = fields[Name], more = fields[More], about = fields[About];
		if (part->is("title") || part->is("section")) return part->widget = newLabel(text, true);
		if (part->is("note") || part->is("label") || part->is("fact")) {
			auto *line = newLabel(part->is("fact") ? fields[Value] : text, false, part->is("note"));
			line->setWordWrap(true);
			if (part->is("fact")) label = text, line->setTextInteractionFlags(Qt::TextSelectableByMouse);
			return part->widget = line;
		}
		if (part->is("say")) {
			auto *box = new QFrame;
			auto *inner = new QVBoxLayout(box);
			inner->setContentsMargins(8, 6, 8, 6);
			if (!text.isEmpty()) inner->addWidget(newLabel(text, true));
			auto *said = new QLabel;
			said->setWordWrap(true);
			said->setTextInteractionFlags(Qt::TextBrowserInteraction);
			said->setOpenExternalLinks(true);
			said->setEnabled(about != "dim");
			inner->addWidget(said);
			if (about == "user" || about == "tool") box->setFrameShape(QFrame::StyledPanel);
			if (!more.isEmpty()) {
				said->setContextMenuPolicy(Qt::CustomContextMenu);
				connect(said, &QWidget::customContextMenuRequested, this, [this, part, said](const QPoint &at) { showOptions(part, part->fields[Name], said->mapToGlobal(at)); });
			}
			part->widget = said;
			return box;
		}
		if (part->is("code") || part->is("area")) {
			auto *area = new QPlainTextEdit;
			area->setReadOnly(part->is("code"));
			area->setTabChangesFocus(true);
			area->setPlaceholderText(part->is("area") ? more : QString());
			if (part->is("code") || kind == "over") area->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
			area->setMinimumHeight(part->is("code") ? 120 : 56);
			if (part->is("area")) connect(area, &QPlainTextEdit::textChanged, this, [this, part, area] { tell(part->fields[Name], area->toPlainText()); });
			area->installEventFilter(this);
			label = text;
			return part->widget = area;
		}
		if (part->is("check")) {
			auto *check = new QCheckBox(text);
			connect(check, &QCheckBox::toggled, this, [this, part](bool on) { tell(part->fields[Name], on ? "yes" : "no"); });
			return part->widget = check;
		}
		if (part->is("button") || part->is("menu")) {
			auto *button = new QPushButton(text);
			button->setDefault(about == "default");
			button->setAutoDefault(about == "default");
			bool isMenu = part->is("menu");
			connect(button, &QPushButton::clicked, this, [this, part, button, isMenu] {
				if (isMenu) showOptions(part, QString(), button->mapToGlobal(QPoint(0, button->height())));
				else tell(part->fields[Name], part->fields[Value]);
			});
			return part->widget = button;
		}
		if (part->is("tool")) {
			auto *tool = new QToolButton;
			QIcon icon = iconOf(more, tool->palette());
			if (icon.isNull()) tool->setText(text);
			else tool->setIcon(icon);
			tool->setAutoRaise(true);
			tool->setToolTip(text);
			tool->setAccessibleName(text);
			bool isSwitch = !fields[Value].isEmpty();
			tool->setCheckable(isSwitch);
			connect(tool, &QToolButton::clicked, this, [this, part, tool, isSwitch] { tell(part->fields[Name], isSwitch ? (tool->isChecked() ? "yes" : "no") : ""); });
			return part->widget = tool;
		}
		if (part->is("web")) {
			// Qt's browser is a large library that few have, so the page opens in the desktop's own.
			auto *open = new QPushButton(text.isEmpty() ? QString("Open Page") : text);
			open->setEnabled(more != "html");
			connect(open, &QPushButton::clicked, this, [part] { QDesktopServices::openUrl(QUrl(part->fields[Value])); });
			return open;
		}
		if (part->is("rows")) {
			auto *rows = new QListWidget;
			rows->setMinimumHeight(80);
			rows->setSpacing(2);
			rows->setAlternatingRowColors(false);
			rows->setContextMenuPolicy(Qt::CustomContextMenu);
			connect(rows, &QListWidget::itemSelectionChanged, this, [this, part, rows] {
				QStringList keys;
				for (QListWidgetItem *it : rows->selectedItems()) keys << it->data(Qt::UserRole).toString();
				if (!keys.isEmpty()) tell(part->fields[Name], keys.join(QChar(0x1f)));
			});
			connect(rows, &QListWidget::itemActivated, this, [this, part](QListWidgetItem *it) { tell(part->fields[Name] + '!', it->data(Qt::UserRole).toString()); });
			connect(rows, &QListWidget::itemChanged, this, [this, part](QListWidgetItem *it) { tell(part->fields[Name] + ":check", it->data(Qt::UserRole).toString()); });
			connect(rows, &QWidget::customContextMenuRequested, this, [this, part, rows](const QPoint &at) {
				QListWidgetItem *it = rows->itemAt(at);
				if (it && !part->fields[More].isEmpty()) rows->setCurrentItem(it), showOptions(part, it->data(Qt::UserRole).toString(), rows->viewport()->mapToGlobal(at));
			});
			part->widget = rows;
			if (text.isEmpty()) return rows;
			auto *whole = new QWidget;
			auto *inner = new QVBoxLayout(whole);
			inner->setContentsMargins(0, 0, 0, 0);
			inner->addWidget(newLabel(text, true));
			inner->addWidget(rows, 1);
			return whole;
		}
		label = text;
		if (part->is("choice") || part->is("radio")) {
			auto *choice = new QComboBox;
			for (const QString &option : more.split('|')) choice->addItem(option.section('=', 1), option.section('=', 0, 0));
			connect(choice, &QComboBox::currentIndexChanged, this, [this, part, choice] { tell(part->fields[Name], choice->currentData().toString()); });
			return part->widget = choice;
		}
		if (part->is("number") || part->is("slider")) {
			auto *number = new QSpinBox;
			number->setRange(more.section('|', 0, 0).toInt(), more.section('|', 1, 1).toInt());
			QString unit = more.section('|', 2, 2);
			if (!unit.isEmpty()) number->setSuffix(' ' + unit);
			connect(number, &QSpinBox::valueChanged, this, [this, part](int value) { tell(part->fields[Name], QString::number(value)); });
			return part->widget = number;
		}
		if (part->is("color") || part->is("maybe")) {
			auto *whole = new QWidget;
			auto *inner = new QHBoxLayout(whole);
			inner->setContentsMargins(0, 0, 0, 0);
			auto *well = new QPushButton;
			well->setFixedWidth(56);
			connect(well, &QPushButton::clicked, this, [this, part, well] {
				QColor color = QColorDialog::getColor(QColor(part->fields[Value]), well);
				if (color.isValid()) tell(part->fields[Name], color.name());
			});
			inner->addWidget(part->widget = well);
			if (part->is("maybe")) {
				inner->addWidget(part->other = new QCheckBox);
				connect(part->other, &QCheckBox::toggled, this, [this, part](bool on) { tell(part->fields[Name], on ? part->fields[Value] : ""); });
			}
			inner->addStretch();
			return whole;
		}
		auto *entry = new QLineEdit;
		entry->setPlaceholderText(part->is("file") || part->is("folder") ? QString() : more);
		entry->setAccessibleName(text.isEmpty() ? more : text);
		if (part->is("password")) entry->setEchoMode(QLineEdit::Password);
		if (part->is("search")) entry->setClearButtonEnabled(true);
		entry->installEventFilter(this);
		connect(entry, &QLineEdit::textEdited, this, [this, part](const QString &now) { tell(part->fields[Name], now); });
		if (!part->is("search")) connect(entry, &QLineEdit::returnPressed, this, [this, part, entry] { tell(part->fields[Name] + '!', entry->text()); });
		// The button in the field empties it without anything being typed.
		else connect(entry, &QLineEdit::textChanged, this, [this, part](const QString &now) { if (now.isEmpty()) tell(part->fields[Name], ""); });
		part->widget = entry;
		if (!part->is("file") && !part->is("folder")) return entry;
		auto *whole = new QWidget;
		auto *inner = new QHBoxLayout(whole);
		inner->setContentsMargins(0, 0, 0, 0);
		auto *browse = new QPushButton("Choose…");
		connect(browse, &QPushButton::clicked, this, [this, part, whole] {
			QString path = part->is("folder") ? QFileDialog::getExistingDirectory(whole) : QFileDialog::getOpenFileName(whole, QString(), QString(), QString(part->fields[More]).replace(';', ' '));
			if (!path.isEmpty()) tell(part->fields[Name], path);
		});
		inner->addWidget(entry, 1);
		inner->addWidget(browse);
		return whole;
	}

	void fillRows(Part &part) {
		auto *rows = static_cast<QListWidget *>(part.widget);
		QStringList chosen = part.fields[Value].split(QChar(0x1f));
		int scroll = rows->verticalScrollBar()->value();
		rows->clear();
		for (const QStringList &fields : part.rows) {
			QString marks = fields[About], text = QString(markOf(marks, "depth").toInt() * 3, ' ');
			if (!markOf(marks, "dot").isEmpty()) text += "● ";
			text += fields[Text];
			for (const char *name : {"right", "key"}) if (QString own = markOf(marks, name); !own.isEmpty()) text += "    " + own;
			if (!fields[More].isEmpty()) text += '\n' + QString(markOf(marks, "depth").toInt() * 3, ' ') + fields[More];
			auto *row = new QListWidgetItem(text);
			row->setData(Qt::UserRole, fields[Name]);
			row->setToolTip(fields[Text]);
			QFont font = rows->font();
			bool isHead = !markOf(marks, "head").isEmpty();
			if (isHead || !markOf(marks, "bold").isEmpty()) font.setBold(true);
			if (!markOf(marks, "mono").isEmpty()) font.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
			row->setFont(font);
			if (QString dot = markOf(marks, "dot"); !dot.isEmpty()) {
				QPixmap picture(10, 10);
				picture.fill(Qt::transparent);
				QPainter painter(&picture);
				painter.setRenderHint(QPainter::Antialiasing);
				painter.setPen(Qt::NoPen), painter.setBrush(QColor(dot));
				painter.drawEllipse(1, 1, 8, 8);
				painter.end();
				row->setIcon(QIcon(picture));
				row->setText(QString(text).remove("● "));
			} else if (QString icon = markOf(marks, "icon"); !icon.isEmpty()) row->setIcon(iconOf(icon, rows->palette()));
			if (QString check = markOf(marks, "check"); !check.isEmpty()) row->setCheckState(check == "1" ? Qt::Checked : Qt::Unchecked);
			if (isHead) row->setFlags(Qt::ItemIsEnabled);
			rows->addItem(row);
			if (chosen.contains(fields[Name])) rows->setCurrentItem(row);
		}
		rows->verticalScrollBar()->setValue(scroll);
	}

	void fill(Part &part) {
		if (!part.widget) return;
		QString value = part.fields[Value], about = part.fields[About];
		if (!part.is("note") && !part.is("say")) part.widget->setEnabled(part.fields[On] == "1");
		if (!about.isEmpty() && about != "default" && about != "focus" && !part.is("say") && !part.is("code")) part.widget->setToolTip(about);
		if (part.is("rows")) fillRows(part);
		else if (part.is("check")) static_cast<QCheckBox *>(part.widget)->setChecked(value == "yes");
		else if (part.is("choice") || part.is("radio")) {
			auto *choice = static_cast<QComboBox *>(part.widget);
			choice->setCurrentIndex(choice->findData(value));
		} else if (part.is("number") || part.is("slider")) static_cast<QSpinBox *>(part.widget)->setValue(int(value.toDouble()));
		else if (part.is("tool")) static_cast<QToolButton *>(part.widget)->setChecked(value == "yes");
		else if (part.is("fact")) static_cast<QLabel *>(part.widget)->setText(value);
		else if (part.is("say")) {
			auto *said = static_cast<QLabel *>(part.widget);
			said->setTextFormat(Qt::MarkdownText);
			said->setText(value.replace(QChar(0x1e), '\n'));
		} else if (part.is("code") || part.is("area")) {
			auto *area = static_cast<QPlainTextEdit *>(part.widget);
			QString text = value.replace(QChar(0x1e), '\n');
			if (area->toPlainText() != text) area->setPlainText(text), area->moveCursor(QTextCursor::End);
		} else if (part.is("color") || part.is("maybe")) {
			QPixmap picture(36, 14);
			picture.fill(QColor(value));
			static_cast<QPushButton *>(part.widget)->setIcon(QIcon(picture));
			static_cast<QPushButton *>(part.widget)->setIconSize(QSize(36, 14));
			if (part.other) part.other->setChecked(part.fields[More] == "1");
		} else if (auto *entry = qobject_cast<QLineEdit *>(part.widget); entry && entry->text() != value) entry->setText(value);
	}

	// ---- Building ----

	void build() {
		auto *outer = static_cast<QVBoxLayout *>(body->layout());
		while (QLayoutItem *it = outer->takeAt(0)) {
			if (it->widget()) it->widget()->hide(), it->widget()->deleteLater();
			delete it;
		}
		auto *whole = new QWidget;
		auto *base = new QVBoxLayout(whole);
		base->setContentsMargins(0, 0, 0, 0);
		QBoxLayout *to = base, *columns = nullptr, *bar = nullptr;
		QGridLayout *grid = nullptr;
		for (auto &part : parts) {
			if (part->is("column")) {
				if (!columns) base->addLayout(columns = new QHBoxLayout, 1);
				columns->addLayout(to = new QVBoxLayout, 1);
				grid = nullptr;
			} else if (part->is("end")) {
				columns = nullptr, grid = nullptr, to = base;
			} else if (part->is("bar")) {
				to->addLayout(bar = new QHBoxLayout);
				grid = nullptr;
			} else if (part->is("endbar")) {
				bar = nullptr;
			} else if (part->is("fill")) {
				(bar ? bar : to)->addStretch();
			} else {
				QString label;
				QWidget *widget = make(part, label);
				bool isTall = part->is("rows") || part->is("code") || part->is("area");
				if (bar) {
					if (!label.isEmpty()) bar->addWidget(newLabel(label));
					if (auto *line = qobject_cast<QLabel *>(widget)) line->setWordWrap(false);
					bar->addWidget(widget, qobject_cast<QLineEdit *>(widget) ? 1 : 0);
				} else if (!label.isEmpty()) {
					if (!grid) to->addLayout(grid = new QGridLayout);
					int row = grid->rowCount();
					grid->addWidget(newLabel(label), row, 0);
					grid->addWidget(widget, row, 1);
				} else {
					grid = nullptr;
					to->addWidget(widget, isTall ? 1 : 0);
				}
			}
		}
		outer->addWidget(whole);
	}

	void openHolder(const QString &title, const QString &flags) {
		body = new QWidget;
		body->setAutoFillBackground(true);
		auto *layout = new QVBoxLayout(body);
		layout->setContentsMargins(10, 10, 10, 10);
		QWidget *over = panelPlace(window, kind);
		if (kind == "window" || kind == "sheet" || !over) {
			auto *dialog = new QDialog(panelPlace(window, "window"));
			auto *inner = new QVBoxLayout(dialog);
			inner->setContentsMargins(0, 0, 0, 0);
			inner->addWidget(body);
			dialog->setModal(kind == "sheet");
			if (place.width() > 0) dialog->resize(place.width(), place.height() > 0 ? place.height() : dialog->sizeHint().height());
			holder = dialog;
		} else if (kind == "side") {
			body->setFixedWidth(place.width() > 0 ? place.width() : 260);
			over->layout()->addWidget(body);
			holder = body;
		} else {
			auto *frame = new QFrame(over);
			frame->setFrameShape(QFrame::StyledPanel);
			frame->setAutoFillBackground(true);
			auto *inner = new QVBoxLayout(frame);
			inner->setContentsMargins(0, 0, 0, 0);
			inner->setSpacing(0);
			if (!title.isEmpty()) {
				auto *head = new QWidget;
				auto *line = new QHBoxLayout(head);
				line->setContentsMargins(10, 6, 6, 0);
				auto *cross = new QToolButton;
				cross->setText("✕"), cross->setAutoRaise(true), cross->setAccessibleName("Close");
				connect(cross, &QToolButton::clicked, this, [this] { tell("!close", ""); });
				line->addWidget(newLabel(title, true), 1);
				line->addWidget(cross);
				if (flags.split(' ').contains("movable")) head->setObjectName("ot-head"), head->installEventFilter(this);
				inner->addWidget(head);
			}
			inner->addWidget(body, 1);
			holder = frame;
		}
		holder->installEventFilter(this);
	}

	void refresh() {
		char *text = ot_panel(core, id);
		QStringList lines = QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts);
		ot_free(text);
		if (lines.isEmpty()) return;
		QStringList head = lines.takeFirst().split('\t'), numbers = head.value(3).split(',');
		if (head.size() < 6 || numbers.size() < 4) return;
		place = QRect(int(numbers[0].toDouble()), int(numbers[1].toDouble()), int(numbers[2].toDouble()), int(numbers[3].toDouble()));
		bool isFirst = !holder;
		if (isFirst) kind = head[1], openHolder(head[4], head[5]);
		if (holder->isWindow()) holder->setWindowTitle(head[4]);
		else if (kind == "over") {
			QSize size(place.width(), place.height() > 0 ? place.height() : holder->sizeHint().height());
			holder->setGeometry(QRect(QPoint(qMax(0, place.x()), qMax(0, place.y())), size));
		}

		std::vector<std::shared_ptr<Part>> now;
		QString look;
		for (const QString &line : std::as_const(lines)) {
			QStringList fields = line.split('\t');
			if (fields.size() < Fields) continue;
			if (fields[Kind] == "row" && !now.empty() && now.back()->is("rows")) {
				now.back()->rows.push_back(fields);
				continue;
			}
			auto part = std::make_shared<Part>();
			part->fields = fields;
			// The widgets stay as long as only values differ.
			look += fields[Kind] + '\t' + fields[Name] + '\t' + fields[Text] + '\t' + (part->is("maybe") ? QString() : fields[More]) + (part->is("say") ? fields[About] : QString()) + '\n';
			now.push_back(part);
		}
		isFilling = true;
		if (look == shape) {
			for (size_t it = 0; it < now.size(); it++) {
				bool isSame = parts[it]->fields == now[it]->fields && parts[it]->rows == now[it]->rows;
				parts[it]->fields = now[it]->fields, parts[it]->rows = now[it]->rows;
				if (!isSame) fill(*parts[it]);
			}
		} else {
			QString focused;
			for (auto &part : parts) if (part->widget && part->widget->hasFocus()) focused = part->fields[Name];
			parts = now;
			build();
			QWidget *wanted = nullptr, *first = nullptr;
			for (auto &part : parts) {
				fill(*part);
				if (!part->widget) continue;
				if (!focused.isEmpty() && part->fields[Name] == focused) wanted = part->widget;
				if (!first && (part->is("search") || part->is("area") || part->fields[About] == "focus")) first = part->widget;
			}
			if (isFirst) holder->show();
			if (!wanted && isFirst && kind != "side" && !head[5].split(' ').contains("quiet")) wanted = first;
			if (wanted) wanted->setFocus();
		}
		isFilling = false;
		shape = look;
		if (kind == "over") holder->raise();
	}
};
