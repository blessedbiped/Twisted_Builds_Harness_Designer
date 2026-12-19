// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/PageWindow.h"

#include <QAction>
#include <QCloseEvent>
#include <QScreen>
#include <QWindow>

namespace tbh::app {

PageWindow::PageWindow(QWidget *page, QWidget *parent)
    : QMainWindow(parent)
    , m_page(page)
    , m_fullScreen(new QAction(tr("&Full Screen"), this))
{
    // Closing a page window never quits the application; the main window does that.
    setAttribute(Qt::WA_QuitOnClose, false);
    setCentralWidget(page);
    page->show();
    m_fullScreen->setCheckable(true);
    m_fullScreen->setShortcut(QKeySequence(Qt::Key_F11));
    m_fullScreen->setShortcutContext(Qt::WindowShortcut);
    m_fullScreen->setToolTip(tr("Fill the screen with this window (F11)"));
    addAction(m_fullScreen); // shortcut only: not in a menu shared with other windows
    connect(m_fullScreen, &QAction::triggered, this, &PageWindow::setFullScreenMode);
}

QWidget *PageWindow::takePage()
{
    QWidget *page = takeCentralWidget();
    if (page) {
        page->hide();
        page->setParent(nullptr);
    }
    m_page = nullptr;
    return page;
}

void PageWindow::moveToScreen(QScreen *screen)
{
    if (!screen || screen == this->screen())
        return;
    const bool full = isFullScreen();
    if (full)
        showNormal();
    // Same size where it fits, centred in the screen's free area.
    const QRect area = screen->availableGeometry();
    QRect frame(QPoint(), size().boundedTo(area.size()));
    frame.moveCenter(area.center());
    if (QWindow *handle = windowHandle())
        handle->setScreen(screen);
    setGeometry(frame);
    if (full)
        showFullScreen();
}

void PageWindow::setFullScreenMode(bool on)
{
    if (on == isFullScreen())
        return;
    if (on)
        showFullScreen();
    else
        showNormal();
}

void PageWindow::closeEvent(QCloseEvent *event)
{
    // The main window takes the page back and deletes this window.
    event->ignore();
    emit closeRequested();
}

void PageWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
        m_fullScreen->setChecked(isFullScreen());
}

} // namespace tbh::app
