#pragma once

#include "core/VmConfig.h"
#include "core/VmImporter.h"
#include "core/VmManager.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace qemubox {

class ImportVmDialog : public QDialog {
    Q_OBJECT

public:
    explicit ImportVmDialog(VmManager* manager, QWidget* parent = nullptr);

    VmConfig importedConfig() const { return m_importedConfig; }

protected:
    void reject() override;

private slots:
    void onBrowseSource();
    void onStartImport();
    void onImportStatus(const QString& text);
    void onImportProgress(int percent);
    void onImportFinished(bool success, const VmConfig& finalConfig, const QString& errorMessage);

private:
    void setControlsEnabled(bool enabled);
    void updateTargetDiskPreview();

    VmManager* m_manager = nullptr;
    VmImporter* m_importer = nullptr;
    ImportInspection m_inspection;
    VmConfig m_importedConfig;

    QLineEdit* m_sourceEdit = nullptr;
    QPushButton* m_browseBtn = nullptr;
    QLabel* m_detectedLabel = nullptr;

    QLineEdit* m_nameEdit = nullptr;
    QComboBox* m_osCombo = nullptr;
    QSpinBox* m_ramSpin = nullptr;
    QSpinBox* m_cpuSpin = nullptr;
    QComboBox* m_displayCombo = nullptr;
    QCheckBox* m_irqchipOffCheck = nullptr;
    QLineEdit* m_targetDiskEdit = nullptr;

    QLabel* m_progressLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QPushButton* m_importBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
};

} // namespace qemubox
