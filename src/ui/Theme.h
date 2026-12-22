#pragma once

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QString>
#include <QStyleFactory>

namespace qemubox::theme {

inline void applyWaluhBoxTheme(QApplication& app) {
    // Force Fusion style so Windows 11 Dark Mode never turns dialog backgrounds dark
    // or makes QLabel/QCheckBox/QRadioButton text white-on-white.
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QPalette pal;
    pal.setColor(QPalette::Window, QColor(0xf3, 0xf5, 0xf8));
    pal.setColor(QPalette::WindowText, QColor(0x1e, 0x29, 0x3b));
    pal.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff));
    pal.setColor(QPalette::AlternateBase, QColor(0xf8, 0xfa, 0xfc));
    pal.setColor(QPalette::ToolTipBase, QColor(0x1e, 0x29, 0x3b));
    pal.setColor(QPalette::ToolTipText, QColor(0xff, 0xff, 0xff));
    pal.setColor(QPalette::Text, QColor(0x0f, 0x17, 0x2a));
    pal.setColor(QPalette::PlaceholderText, QColor(0x94, 0xa3, 0xb8));
    pal.setColor(QPalette::Button, QColor(0xff, 0xff, 0xff));
    pal.setColor(QPalette::ButtonText, QColor(0x1e, 0x29, 0x3b));
    pal.setColor(QPalette::BrightText, QColor(0xff, 0xff, 0xff));
    pal.setColor(QPalette::Link, QColor(0x1d, 0x6f, 0xd8));
    pal.setColor(QPalette::Highlight, QColor(0x25, 0x63, 0xeb));
    pal.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));

    // Disabled state colors
    pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x94, 0xa3, 0xb8));
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(0x94, 0xa3, 0xb8));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x94, 0xa3, 0xb8));
    pal.setColor(QPalette::Disabled, QPalette::Base, QColor(0xf1, 0xf5, 0xf9));

    app.setPalette(pal);

    app.setStyleSheet(QStringLiteral(R"(
        QMainWindow, QDialog {
            background-color: #f3f5f8;
            color: #1e293b;
            font-family: "Segoe UI", sans-serif;
            font-size: 9.5pt;
        }
        QWidget {
            color: #1e293b;
            font-family: "Segoe UI", sans-serif;
            font-size: 9.5pt;
        }
        QLabel {
            background-color: transparent;
            color: #1e293b;
        }
        QMenuBar {
            background-color: #ffffff;
            color: #1e293b;
            border-bottom: 1px solid #d8dee6;
            padding: 2px 6px;
        }
        QMenuBar::item {
            background: transparent;
            padding: 4px 10px;
            border-radius: 4px;
        }
        QMenuBar::item:selected {
            background-color: #e6f0fb;
            color: #0b5cab;
        }
        QMenu {
            background-color: #ffffff;
            color: #1e293b;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 24px 6px 12px;
            border-radius: 4px;
        }
        QMenu::item:selected {
            background-color: #e6f0fb;
            color: #0b5cab;
        }
        QMenu::item:disabled {
            color: #94a3b8;
        }
        QMenu::separator {
            height: 1px;
            background: #e2e8f0;
            margin: 4px 8px;
        }
        QToolBar {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #eef2f6);
            border-bottom: 1px solid #cfd8e3;
            spacing: 4px;
            padding: 6px 10px;
        }
        QToolBar::separator {
            width: 1px;
            background-color: #cbd5e1;
            margin: 6px 6px;
        }
        QToolButton {
            background-color: transparent;
            border: 1px solid transparent;
            border-radius: 6px;
            padding: 6px 10px;
            min-width: 66px;
            font-weight: 600;
            color: #1e293b;
        }
        QToolButton:hover {
            background-color: #e3eefc;
            border: 1px solid #93c5fd;
            color: #0b5cab;
        }
        QToolButton:pressed {
            background-color: #cde0f9;
        }
        QToolButton:disabled {
            color: #94a3b8;
        }
        QSplitter::handle {
            background-color: #d5dde7;
        }
        QSplitter::handle:horizontal {
            width: 2px;
            margin: 2px 4px;
        }
        QSplitter::handle:hover {
            background-color: #3b82f6;
        }
        QListWidget {
            background-color: #ffffff;
            color: #1e293b;
            border: 1px solid #cfd8e3;
            border-radius: 6px;
            outline: none;
            padding: 4px;
        }
        QListWidget::item {
            padding: 8px 10px;
            border-radius: 5px;
            margin-bottom: 2px;
            border: 1px solid transparent;
            color: #1e293b;
        }
        QListWidget::item:hover {
            background-color: #f0f6ff;
        }
        QListWidget::item:selected {
            background-color: #dbeafe;
            border: 1px solid #3b82f6;
            color: #0f172a;
        }
        QGroupBox {
            background-color: #ffffff;
            border: 1px solid #d5dde7;
            border-radius: 8px;
            margin-top: 14px;
            padding: 14px 12px 12px 12px;
            font-weight: 600;
            color: #0b5cab;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            left: 12px;
            top: 2px;
            padding: 0 6px;
            background-color: #ffffff;
            color: #0b5cab;
        }
        QLineEdit, QSpinBox, QComboBox {
            background-color: #ffffff;
            color: #0f172a;
            border: 1px solid #cbd5e1;
            border-radius: 5px;
            padding: 5px 8px;
            min-height: 22px;
            selection-background-color: #2563eb;
            selection-color: #ffffff;
        }
        QLineEdit:focus, QSpinBox:focus, QComboBox:focus {
            border: 1.5px solid #2563eb;
        }
        QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled {
            background-color: #f1f5f9;
            color: #94a3b8;
            border-color: #e2e8f0;
        }
        QComboBox::drop-down {
            border: none;
            width: 22px;
        }
        QComboBox QAbstractItemView {
            background-color: #ffffff;
            color: #0f172a;
            border: 1px solid #cbd5e1;
            selection-background-color: #dbeafe;
            selection-color: #0f172a;
        }
        QCheckBox, QRadioButton {
            background-color: transparent;
            color: #1e293b;
            spacing: 8px;
            padding: 2px 0;
        }
        QCheckBox:disabled, QRadioButton:disabled {
            color: #94a3b8;
        }
        QTabWidget::pane {
            border: 1px solid #cfd8e3;
            background-color: #ffffff;
            border-radius: 6px;
            top: -1px;
        }
        QTabBar::tab {
            background-color: #e8edf3;
            border: 1px solid #cfd8e3;
            border-bottom: none;
            border-top-left-radius: 6px;
            border-top-right-radius: 6px;
            padding: 7px 16px;
            margin-right: 3px;
            font-weight: 600;
            color: #475569;
        }
        QTabBar::tab:hover {
            background-color: #f1f5f9;
            color: #1e293b;
        }
        QTabBar::tab:selected {
            background-color: #ffffff;
            color: #0b5cab;
            border-bottom: 1px solid #ffffff;
        }
        QPushButton {
            background-color: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 5px;
            padding: 6px 14px;
            min-height: 20px;
            font-weight: 600;
            color: #1e293b;
        }
        QPushButton:hover {
            background-color: #f1f5f9;
            border-color: #94a3b8;
        }
        QPushButton:pressed {
            background-color: #e2e8f0;
        }
        QPushButton:disabled {
            background-color: #f8fafc;
            color: #94a3b8;
            border-color: #e2e8f0;
        }
        QPushButton#primaryBtn {
            background-color: #1d6fd8;
            border: 1px solid #1558b0;
            color: #ffffff;
        }
        QPushButton#primaryBtn:hover {
            background-color: #175eb8;
        }
        QPushButton#primaryBtn:pressed {
            background-color: #124c96;
        }
        QPushButton#dangerBtn {
            background-color: #dc2626;
            border: 1px solid #b91c1c;
            color: #ffffff;
        }
        QPushButton#dangerBtn:hover {
            background-color: #b91c1c;
        }
        QStatusBar {
            background-color: #ffffff;
            color: #334155;
            border-top: 1px solid #d8dee6;
        }
        QStatusBar::item {
            border: none;
        }
        QPlainTextEdit#consoleLog {
            background-color: #0f172a;
            color: #e2e8f0;
            font-family: "Cascadia Code", "Consolas", monospace;
            font-size: 9pt;
            border: 1px solid #334155;
            border-radius: 6px;
            padding: 8px;
        }
    )"));
}

} // namespace qemubox::theme
