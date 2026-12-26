// openTerm2 with Qt 6, for KDE Plasma and LXQt.
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QHash>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMenuBar>
#include <QPainter>
#include <QSocketNotifier>
#include <QStyleHints>
#include <QTimer>
#include <QUrl>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>

#include "blur.h"
#include "openterm2.h"

static constexpr double wheelStep = 48.0;
static ot *core;

static uint32_t held(Qt::KeyboardModifiers state) {
	return (state & Qt::ShiftModifier ? OT_SHIFT : 0) | (state & Qt::ControlModifier ? OT_CONTROL : 0) |
		(state & Qt::AltModifier ? OT_ALT : 0) | (state & Qt::MetaModifier ? OT_LOGO : 0);
}

#include "settings-qt.h"
#include "panels-qt.h"

// The widget that shows the core's picture.
class View : public QWidget {
public:
	uint64_t id;
	int ground = 0; // As OT_GROUND says it.
	struct blurred blurred = {};

	View(uint64_t id, QWidget *parent) : QWidget(parent), id(id) {
		setFocusPolicy(Qt::StrongFocus);
		setMouseTracking(true);
		setAttribute(Qt::WA_InputMethodEnabled);
		setAttribute(Qt::WA_OpaquePaintEvent);
		setMinimumSize(160, 80);
		setAcceptDrops(true);
	}
	~View() override { blur_end(&blurred); }

	void placeBlur() {
		QWindow *own = window()->windowHandle();
		if (ground < 2 || !blur.can || !own) return blur_end(&blurred);
		// On Wayland this is the window's surface. It was only a number in older versions of Qt.
		WId surface = own->winId();
		if (surface < 0x10000) return;
		QPoint at = mapTo(window(), QPoint(0, 0));
		// Where a desktop leaves title bars to its apps, Qt draws one, and this has its shadow too.
		QMargins frame = own->frameMargins();
		at += QPoint(frame.left(), frame.top());
		blur_place(&blurred, reinterpret_cast<wl_surface *>(surface), at.x(), at.y(), width(), height(), 0);
	}

	void tellLook() {
		QPalette colors = palette();
		QColor text = colors.color(QPalette::WindowText), window = colors.color(QPalette::Window);
		static QString before;
		QString now = text.name() + window.name() + colors.color(QPalette::Highlight).name() + font().family();
		if (now == before) return;
		before = now;
		ot_look(core, text.lightnessF() > window.lightnessF(), colors.color(QPalette::Highlight).rgb() | 0xff000000u, window.rgb() | 0xff000000u,
			text.rgb() | 0xff000000u, font().family().toUtf8().constData());
	}

protected:
	bool event(QEvent *event) override {
		// Tab would go to the next widget, and shortcuts to the menus. Both belong to the terminal.
		if (event->type() == QEvent::ShortcutOverride) {
			event->accept();
			return true;
		}
		if (event->type() == QEvent::KeyPress) {
			keyPressEvent(static_cast<QKeyEvent *>(event));
			return true;
		}
		if (event->type() == QEvent::DevicePixelRatioChange) tellSize();
		return QWidget::event(event);
	}

	void changeEvent(QEvent *event) override {
		if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) tellLook();
		QWidget::changeEvent(event);
	}

	void tellSize() { ot_resize(core, id, width(), height(), devicePixelRatioF()); }
	void resizeEvent(QResizeEvent *) override { tellSize(); }
	void showEvent(QShowEvent *) override { tellLook(); }
	// The surface goes, and there is another one when the window comes back.
	void hideEvent(QHideEvent *) override { blur_end(&blurred); }

	void paintEvent(QPaintEvent *) override {
		ot_picture picture;
		if (!ot_draw(core, id, &picture)) return;
		placeBlur();
		QImage image(reinterpret_cast<const uchar *>(picture.pixels), picture.width, picture.height, qsizetype(picture.width) * 4,
			QImage::Format_ARGB32_Premultiplied);
		image.setDevicePixelRatio(devicePixelRatioF());
		QPainter painter(this);
		painter.setCompositionMode(QPainter::CompositionMode_Source);
		painter.drawImage(0, 0, image);
	}

	void keyPressEvent(QKeyEvent *event) override {
		// On X11 and Wayland this is the keysym.
		uint32_t sym = event->nativeVirtualKey(), bits = held(event->modifiers());
		QString text = event->text();
		if (bits & (OT_CONTROL | OT_ALT)) {
			// With another alphabet, Qt knows which Latin letter is on this key.
			if (event->key() >= 0x20 && event->key() < 0x7f && (sym > 0x7e || sym == 0)) sym = QChar(event->key()).toLower().unicode();
			if (sym >= 0x20 && sym < 0x7f) text = QChar(sym);
		}
		event->setAccepted(ot_key(core, id, sym, bits, text.toUtf8().constData()));
	}

	void keyReleaseEvent(QKeyEvent *event) override {
		if (!event->isAutoRepeat()) ot_key_up(core, id, event->nativeVirtualKey(), held(event->modifiers()));
	}

	// The input method's own window is beside the cursor.
	QVariant inputMethodQuery(Qt::InputMethodQuery query) const override {
		if (query != Qt::ImCursorRectangle) return QWidget::inputMethodQuery(query);
		double place[3];
		ot_caret(core, id, place);
		return QRectF(place[0], place[1], 1, qMax(1.0, place[2]));
	}

	void dragEnterEvent(QDragEnterEvent *event) override {
		if (event->mimeData()->hasUrls() || event->mimeData()->hasText()) event->acceptProposedAction();
	}
	void dropEvent(QDropEvent *event) override {
		QByteArray paths;
		for (const QUrl &url : event->mimeData()->urls()) if (url.isLocalFile()) paths += url.toLocalFile().toUtf8() + '\n';
		QByteArray text = event->mimeData()->text().toUtf8();
		if (!paths.isEmpty()) ot_drop(core, id, event->position().x(), event->position().y(), paths.constData(), held(event->modifiers()));
		else ot_paste(core, id, text.constData(), size_t(text.size()));
		event->acceptProposedAction();
		setFocus();
	}

	void inputMethodEvent(QInputMethodEvent *event) override {
		if (!event->commitString().isEmpty()) ot_text(core, id, event->commitString().toUtf8().constData());
		event->accept();
	}

	void focusInEvent(QFocusEvent *) override { ot_focus(core, id, true); }
	void focusOutEvent(QFocusEvent *) override { ot_focus(core, id, false); }
	void leaveEvent(QEvent *) override { ot_leave(core, id); }
	void mouseMoveEvent(QMouseEvent *event) override { ot_move(core, id, event->position().x(), event->position().y(), held(event->modifiers())); }
	void mousePressEvent(QMouseEvent *event) override { press(event, true); }
	void mouseDoubleClickEvent(QMouseEvent *event) override { press(event, true); }
	void mouseReleaseEvent(QMouseEvent *event) override { press(event, false); }

	void wheelEvent(QWheelEvent *event) override {
		QPointF by = event->hasPixelDelta() ? QPointF(event->pixelDelta()) : QPointF(event->angleDelta()) / 120.0 * wheelStep;
		ot_scroll(core, id, -by.x(), -by.y(), held(event->modifiers()));
		event->accept();
	}

private:
	int clicks = 0;
	ulong lastTime = 0;
	QPointF lastPlace;

	void press(QMouseEvent *event, bool pressed) {
		int button = event->button() == Qt::LeftButton ? 0 : event->button() == Qt::MiddleButton ? 1 : event->button() == Qt::RightButton ? 2 : -1;
		if (button < 0) return;
		QPointF place = event->position();
		if (pressed) {
			bool isAgain = event->timestamp() - lastTime < ulong(QApplication::doubleClickInterval()) && (place - lastPlace).manhattanLength() < 6;
			clicks = isAgain ? clicks % 4 + 1 : 1;
			lastTime = event->timestamp(), lastPlace = place;
		}
		ot_button(core, id, button, pressed, clicks, place.x(), place.y(), held(event->modifiers()));
	}
};

class Window : public QMainWindow {
public:
	View *view;
	QWidget *side; // Beside the view, for panels.
	bool isCompact = false; // Without a title bar and a menu bar, since the core draws one bar for all.

	Window(uint64_t id, int width, int height) : view(new View(id, this)) {
		setWindowTitle("openTerm2");
		setAttribute(Qt::WA_TranslucentBackground);
		auto *room = new QWidget;
		auto *line = new QHBoxLayout(room);
		line->setContentsMargins(0, 0, 0, 0), line->setSpacing(0);
		side = new QWidget;
		side->setAutoFillBackground(true); // The window itself has no ground.
		auto *stack = new QHBoxLayout(side);
		stack->setContentsMargins(0, 0, 0, 0);
		line->addWidget(view, 1);
		line->addWidget(side);
		setCentralWidget(room);
		fillMenus();
		applyFrame();
		// A global menu bar takes no room in the window.
		int bar = menuBar()->isNativeMenuBar() || isCompact ? 0 : menuBar()->sizeHint().height();
		resize(width, height + bar);
	}

	void applyFrame() {
		char *frame = ot_frame(core, view->id);
		bool wanted = !QByteArray(frame).startsWith("regular");
		ot_free(frame);
		if (wanted == isCompact) return;
		isCompact = wanted;
		bool wasSeen = isVisible();
		QSize size = this->size();
		if (!menuBar()->isNativeMenuBar()) menuBar()->setVisible(!wanted);
		// This hides the window.
		setWindowFlag(Qt::FramelessWindowHint, wanted);
		if (!wasSeen) return;
		resize(size);
		show();
		view->setFocus();
	}

	void drag(int edges) {
		if (!windowHandle()) return;
		if (!edges) {
			windowHandle()->startSystemMove();
			return;
		}
		Qt::Edges all;
		if (edges & 1) all |= Qt::TopEdge;
		if (edges & 2) all |= Qt::BottomEdge;
		if (edges & 4) all |= Qt::LeftEdge;
		if (edges & 8) all |= Qt::RightEdge;
		windowHandle()->startSystemResize(all);
	}

	void fillMenus() {
		menuBar()->clear();
		addItems(nullptr, ot_menus(core));
	}

	void showContext(int x, int y) {
		auto *menu = new QMenu(this);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		addItems(menu, ot_context(core, view->id));
		menu->popup(view->mapToGlobal(QPoint(x, y)));
	}

	// Adds menus to the bar, or entries to a menu.
	void addItems(QMenu *first, char *all) {
		QStringList lines = QString::fromUtf8(all).split('\n', Qt::SkipEmptyParts);
		// The menu of each depth. A menu at the pointer starts one deeper than the bar.
		QMenu *menus[8] = {nullptr, first};
		for (int at = 0; at < lines.size(); at++) {
			QStringList fields = lines[at].split('\t');
			if (fields.size() < 6) continue;
			int depth = qBound(0, fields[0].toInt(), 6);
			QMenu *menu = menus[depth];
			bool hasMore = at + 1 < lines.size() && lines[at + 1].section('\t', 0, 0).toInt() > depth;
			if (depth == 0) {
				menus[1] = menuBar()->addMenu(fields[5]);
			} else if (!menu) {
				continue;
			} else if (hasMore) {
				menus[depth + 1] = menu->addMenu(fields[5]);
			} else if (fields[5] == "-") {
				menu->addSeparator();
			} else {
				// What comes after the tab is only shown. The core knows the shortcut already.
				QAction *action = menu->addAction(fields[4].isEmpty() ? fields[5] : fields[5] + '\t' + fields[4]);
				action->setEnabled(fields[2] == "1");
				action->setCheckable(fields[3] == "1");
				action->setChecked(fields[3] == "1");
				int number = fields[1].toInt();
				QObject::connect(action, &QAction::triggered, view, [this, number] { ot_choose(core, view->id, number); });
			}
		}
		ot_free(all);
	}

protected:
	void changeEvent(QEvent *event) override {
		if (event->type() == QEvent::WindowStateChange) {
			ot_state(core, view->id, "full", isFullScreen());
			ot_state(core, view->id, "maximized", isMaximized());
			if (!menuBar()->isNativeMenuBar()) menuBar()->setVisible(!isCompact && !isFullScreen());
		}
		QMainWindow::changeEvent(event);
	}

	void closeEvent(QCloseEvent *event) override {
		event->ignore();
		ot_close(core, view->id);
	}
};

static QHash<uint64_t, Window *> windows;
static QHash<int, QSocketNotifier *> watches;

static QWidget *panelPlace(uint64_t id, const QString &kind) {
	Window *window = windows.value(id);
	return !window ? nullptr : kind == "side" ? window->side : kind == "over" ? static_cast<QWidget *>(window->view) : window;
}
static void takeFocus(uint64_t id) { if (Window *window = windows.value(id)) window->view->setFocus(); }

static void askFile(const QString &how) {
	QWidget *over = QApplication::activeWindow();
	QChar sign = how.isEmpty() ? QChar('<') : how[0];
	QString name = how.mid(1).section('|', 0, 0), pattern = how.contains('|') ? name + " (" + how.section('|', 1).replace(';', ' ') + ')' : QString();
	QStringList paths;
	if (sign == '>') paths << QFileDialog::getSaveFileName(over, QString(), name);
	else if (sign == '/') paths << QFileDialog::getExistingDirectory(over);
	else if (sign == '*') paths = QFileDialog::getOpenFileNames(over, QString(), QString(), pattern);
	else paths << QFileDialog::getOpenFileName(over, QString(), QString(), pattern);
	ot_file(core, paths.join('\n').toUtf8().constData());
}

static void styleWindow(Window *window, const QString &style, bool on) {
	if (style == "hidden") return window->setVisible(!on);
	if (style == "minimized" && on) window->showMinimized();
	if (style == "maximized") on ? window->showMaximized() : window->showNormal();
	if (style.contains("bare")) window->applyFrame(), window->setWindowFlag(Qt::FramelessWindowHint, on || window->isCompact), window->show();
	QScreen *screen = window->screen();
	if (!on || !screen) return;
	// Where a window is, only X11 lets it say. The size counts everywhere.
	QRect room = screen->availableGeometry(), own = window->geometry();
	if (style.endsWith("_wide")) own.setWidth(room.width());
	if (style.endsWith("_tall")) own.setHeight(room.height());
	if (style.startsWith("left")) own.moveLeft(room.left());
	if (style.startsWith("right")) own.moveRight(room.right());
	if (style.startsWith("top")) own.moveTop(room.top());
	if (style.startsWith("bottom")) own.moveBottom(room.bottom());
	if (style != "minimized" && style != "maximized") window->setGeometry(own);
}

// KDE's buttons, which are letters in the settings of its window manager. Others have theirs on the right.
static void tellButtons(bool hasMenuBar) {
	QSettings all(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kwinrc", QSettings::IniFormat);
	auto spell = [](const QString &letters) {
		QStringList names;
		for (QChar it : letters) names << (it == 'X' ? "close" : it == 'I' ? "minimize" : it == 'A' ? "maximize" : "");
		names.removeAll("");
		return names.join(',');
	};
	bool isKde = qgetenv("XDG_CURRENT_DESKTOP").contains("KDE");
	QString left = isKde ? spell(all.value("org.kde.kdecoration2/ButtonsOnLeft", "").toString()) : QString();
	QString right = spell(isKde ? all.value("org.kde.kdecoration2/ButtonsOnRight", "IAX").toString() : QString("IAX"));
	ot_own_frame(core, (left + ':' + (hasMenuBar ? "menu," : "") + right).toUtf8().constData(), true);
}

static void showNamedPointer(Window *window, const QString &name) {
	static const QHash<QString, Qt::CursorShape> shapes = {
		{"default", Qt::ArrowCursor}, {"pointer", Qt::PointingHandCursor}, {"text", Qt::IBeamCursor}, {"vertical-text", Qt::IBeamCursor}, {"crosshair", Qt::CrossCursor},
		{"cell", Qt::CrossCursor}, {"wait", Qt::WaitCursor}, {"progress", Qt::BusyCursor}, {"help", Qt::WhatsThisCursor}, {"move", Qt::SizeAllCursor}, {"all-scroll", Qt::SizeAllCursor},
		{"grab", Qt::OpenHandCursor}, {"grabbing", Qt::ClosedHandCursor}, {"not-allowed", Qt::ForbiddenCursor}, {"no-drop", Qt::ForbiddenCursor}, {"copy", Qt::DragCopyCursor},
		{"alias", Qt::DragLinkCursor}, {"n-resize", Qt::SizeVerCursor}, {"s-resize", Qt::SizeVerCursor}, {"ns-resize", Qt::SizeVerCursor}, {"e-resize", Qt::SizeHorCursor},
		{"w-resize", Qt::SizeHorCursor}, {"ew-resize", Qt::SizeHorCursor}, {"nw-resize", Qt::SizeFDiagCursor}, {"se-resize", Qt::SizeFDiagCursor}, {"nwse-resize", Qt::SizeFDiagCursor},
		{"ne-resize", Qt::SizeBDiagCursor}, {"sw-resize", Qt::SizeBDiagCursor}, {"nesw-resize", Qt::SizeBDiagCursor}, {"col-resize", Qt::SplitHCursor}, {"row-resize", Qt::SplitVCursor},
	};
	window->view->setCursor(shapes.value(name, Qt::ArrowCursor));
}

static void asked(void *data, int request, uint64_t id, int64_t a, int64_t b, const char *text, size_t length) {
	static QTimer *timer, *menus;
	Window *window = windows.value(id);
	auto clipboard = [&] { return a == 1 ? QClipboard::Selection : QClipboard::Clipboard; };
	switch (request) {
	case OT_WATCH:
		if (QSocketNotifier *old = watches.take(int(a))) {
			old->setEnabled(false);
			old->deleteLater();
		}
		if (b) {
			auto *notifier = new QSocketNotifier(qintptr(a), QSocketNotifier::Read);
			QObject::connect(notifier, &QSocketNotifier::activated, notifier, [fd = int(a)] { ot_ready(core, fd); });
			watches.insert(int(a), notifier);
		}
		break;
	case OT_TIMER:
		if (!timer) {
			timer = new QTimer(qApp);
			timer->setSingleShot(true);
			QObject::connect(timer, &QTimer::timeout, timer, [] { ot_tick(core); });
		}
		if (a < 0) timer->stop();
		else timer->start(int(a));
		break;
	case OT_REDRAW: if (window) window->view->update(); break;
	case OT_OPEN:
		window = new Window(id, int(a), int(b));
		windows.insert(id, window);
		window->show();
		window->view->setFocus();
		break;
	case OT_CLOSE:
		if (!window) break;
		Panel::windowGone(id);
		windows.remove(id);
		window->hide();
		window->deleteLater();
		if (windows.isEmpty()) delete SettingsWindow::open.data(), QCoreApplication::quit();
		break;
	case OT_TITLE: if (window) window->setWindowTitle(QString::fromUtf8(text)); break;
	case OT_MENUS:
		if (!menus) {
			menus = new QTimer(qApp);
			menus->setSingleShot(true);
			QObject::connect(menus, &QTimer::timeout, menus, [] { for (Window *it : std::as_const(windows)) it->fillMenus(); });
		}
		menus->start(0);
		break;
	case OT_COPY: QGuiApplication::clipboard()->setText(QString::fromUtf8(text, qsizetype(length)), clipboard()); break;
	case OT_PASTE: {
		QByteArray pasted = QGuiApplication::clipboard()->text(clipboard()).toUtf8();
		ot_paste(core, id, pasted.constData(), size_t(pasted.size()));
		break;
	}
	case OT_POINTER: {
		static const Qt::CursorShape shapes[] = {Qt::ArrowCursor, Qt::IBeamCursor, Qt::PointingHandCursor, Qt::SplitHCursor, Qt::SplitVCursor};
		if (window) window->view->setCursor(shapes[a]);
		break;
	}
	case OT_URL: QDesktopServices::openUrl(QUrl(QString::fromUtf8(text))); break;
	case OT_FULL_SCREEN: if (window) window->setWindowState(window->windowState() ^ Qt::WindowFullScreen); break;
	case OT_BELL: QApplication::beep(); break;
	case OT_CONTEXT: if (window) window->showContext(int(a), int(b)); break;
	case OT_SHOW_SETTINGS: SettingsWindow::present(); break;
	case OT_SETTINGS:
		// Showing a window again runs its events, so this comes after the core is done.
		QTimer::singleShot(0, qApp, [] { for (Window *it : windows.values()) it->applyFrame(); });
		SettingsWindow::changed();
		break;
	case OT_DRAG: if (window) window->drag(int(a)); break;
	case OT_GROUND: if (window) window->view->ground = int(a), window->view->update(); break;
	case OT_POINTER_NAME: if (window) showNamedPointer(window, QString::fromUtf8(text)); break;
	case OT_PANEL: Panel::changed(uint64_t(a), id); break;
	case OT_PANEL_GONE: Panel::gone(uint64_t(a)); break;
	// Qt looks for it there when a window wants to come to the front.
	case OT_TOKEN: qputenv("XDG_ACTIVATION_TOKEN", text); break;
	case OT_RAISE: if (window) window->show(), window->raise(), window->activateWindow(); break;
	case OT_RESIZE: if (window) window->resize(window->size() + QSize(int(a), int(b)) - window->view->size()); break;
	case OT_STYLE: if (window) styleWindow(window, QString::fromUtf8(text), a); break;
	case OT_ATTENTION: if (window && a) QApplication::alert(window); break;
	// The dialog has an event loop of its own, and the core must not wait for that.
	case OT_FILE: QTimer::singleShot(0, qApp, [how = QString::fromUtf8(text)] { askFile(how); }); break;
	case OT_COPY_STYLED: {
		auto *data = new QMimeData;
		data->setText(QString::fromUtf8(text, qsizetype(a)));
		data->setHtml(QString::fromUtf8(text + a, qsizetype(length) - qsizetype(a)));
		QGuiApplication::clipboard()->setMimeData(data);
		break;
	}
	case OT_QUIT: QCoreApplication::quit(); break;
	case OT_HIDE: for (Window *it : std::as_const(windows)) it->setVisible(!a); break;
	}
}

int main(int count, char **arguments) {
	int none = 1;
	QApplication application(none, arguments);
	QCoreApplication::setApplicationName("openterm2");
	QGuiApplication::setApplicationDisplayName("openTerm2");
	QGuiApplication::setDesktopFileName("openterm2");
	QGuiApplication::setWindowIcon(QIcon::fromTheme("openterm2"));
	QApplication::setQuitOnLastWindowClosed(false);
	core = ot_start(asked, nullptr, count, arguments, false);
	// The desktop's font for terminals. There are 96 of our points in an inch, and 72 of a font's.
	QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	double size = fixed.pointSizeF() > 0 ? fixed.pointSizeF() * 96 / 72 : fixed.pixelSize();
	ot_font(core, fixed.family().toUtf8().constData(), size);
	ot_own_panels(core);
	auto *wayland = application.nativeInterface<QNativeInterface::QWaylandApplication>();
	ot_can_blur(core, wayland && blur_start(wayland->display()));
	tellButtons(!QMenuBar().isNativeMenuBar());
	ot_connect(core);
	ot_open(core);
	int status = application.exec();
	ot_end(core);
	return status;
}
