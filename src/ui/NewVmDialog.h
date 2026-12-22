#pragma once

#include "core/VmConfig.h"
#include "core/VmManager.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QRadioButton;
class QSpinBox;

namespace qemubox {

class NewVmDialog : public QDialog {
    Q_OBJECT

public:
    explicit NewVmDialog(VmManager* manager, QWidget* parent = nullptr);

    VmConfig resultConfig() const { return m_result; }

private slots:
    void onBrowseIso();
    void onBrowseExistingDisk();
    void onDiskModeToggled();
    void onOsFamilyChanged(int index);
    void onOsVariantChanged(int index);
    void onNameOrIsoChanged();
    void onCreateClicked();

private:
    void autoDetectOsFromText(const QString& text);

    VmManager* m_manager = nullptr;
    VmConfig m_result;
    bool m_userTouchedOs = false;

    QLineEdit* m_nameEdit = nullptr;
    QComboBox* m_osFamilyCombo = nullptr;
    QComboBox* m_osVariantCombo = nullptr;
    QSpinBox* m_ramSpin = nullptr;
    QSpinBox* m_cpuSpin = nullptr;
    QLineEdit* m_isoEdit = nullptr;

    QRadioButton* m_createNewDiskRadio = nullptr;
    QRadioButton* m_useExistingDiskRadio = nullptr;
    QSpinBox* m_diskSizeSpin = nullptr;
    QLineEdit* m_existingDiskEdit = nullptr;
    QCheckBox* m_irqchipOffCheck = nullptr;
};

} // namespace qemubox
