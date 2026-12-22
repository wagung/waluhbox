#pragma once

#include "core/VmConfig.h"

#include <QDialog>

class QLineEdit;

namespace qemubox {

class PreferencesDialog : public QDialog {
    Q_OBJECT

public:
    explicit PreferencesDialog(const AppSettings& current, QWidget* parent = nullptr);

    AppSettings resultSettings() const;

private slots:
    void onBrowseQemu();
    void onBrowseQemuImg();
    void onBrowseVmFolder();
    void onAutoDetect();

private:
    QLineEdit* m_qemuPathEdit = nullptr;
    QLineEdit* m_qemuImgPathEdit = nullptr;
    QLineEdit* m_vmFolderEdit = nullptr;
};

} // namespace qemubox
