// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>

class QScreen;

namespace tbh::app {

// A top-level window holding one page of the main window (the schematic, the layout or the
// BOM), so it can go on another screen: the schematic on one monitor and the layout on the
// other, or the BOM on a TV across the bench. The page widget is moved in, not copied; the
// main window takes it back with takePage(). Closing the window asks the main window to do
// that (closeRequested) instead of closing.
class PageWindow : public QMainWindow
{
    Q_OBJECT

public:
    PageWindow(QWidget *page, QWidget *parent = nullptr);

    QWidget *page() const { return m_page; }
    // Removes the page (unparented, hidden) so the main window can put it back in a tab.
    QWidget *takePage();

    // Moves the window onto `screen`, keeping full screen if it was.
    void moveToScreen(QScreen *screen);
    bool isFullScreenMode() const { return isFullScreen(); }
    void setFullScreenMode(bool on);
    // F11 (this window only).
    QAction *fullScreenAction() const { return m_fullScreen; }

signals:
    void closeRequested();

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    QWidget *m_page;
    QAction *m_fullScreen;
};

} // namespace tbh::app
