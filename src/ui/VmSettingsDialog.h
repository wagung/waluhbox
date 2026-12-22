#pragma once

#include "core/VmConfig.h"

#include <QDialog>
#include <QList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;

namespace qemubox {

class VmSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit VmSettingsDialog(const VmConfig& config, bool isVmRunning = false, QWidget* parent = nullptr);

    VmConfig resultConfig() const;

private slots:
    void onAddNetworkAdapter();
    void onRemoveNetworkAdapter();
    void onSelectedAdapterChanged(int row);
    void onAdapterFieldChanged();

private:
    void refreshAdapterList(int selectRow = -1);
    void populateBridgeAdapters();
    void loadAdapterToEditor(int row);
    QString nextAdapterId() const;

    VmConfig m_original;
    bool m_isVmRunning = false;
    QList<NetworkAdapterConfig> m_adapters;
    bool m_updatingAdapterUi = false;

    QListWidget* m_categoryList = nullptr;
    QStackedWidget* m_pages = nullptr;

    // General
    QLineEdit* m_nameEdit = nullptr;
    QComboBox* m_osCombo = nullptr;

    // System & WHPX
    QSpinBox* m_ramSpin = nullptr;
    QSpinBox* m_cpuSpin = nullptr;
    QComboBox* m_machineCombo = nullptr;
    QComboBox* m_cpuModelCombo = nullptr;
    QCheckBox* m_irqchipOffCheck = nullptr;
    QComboBox* m_bootOrderCombo = nullptr;

    // Display
    QComboBox* m_vgaCombo = nullptr;
    QComboBox* m_displayBackendCombo = nullptr;

    // Storage
    QLineEdit* m_diskPathEdit = nullptr;
    QLineEdit* m_isoPathEdit = nullptr;

    // Multi-NIC Network
    QListWidget* m_nicList = nullptr;
    QPushButton* m_addNicBtn = nullptr;
    QPushButton* m_removeNicBtn = nullptr;
    QCheckBox* m_nicEnabledCheck = nullptr;
    QComboBox* m_networkModeCombo = nullptr;
    QComboBox* m_nicModelCombo = nullptr;
    QLineEdit* m_macEdit = nullptr;
    QPushButton* m_genMacBtn = nullptr;
    QComboBox* m_bridgeAdapterCombo = nullptr;
    QPushButton* m_refreshBridgeBtn = nullptr;
    QPushButton* m_openNcpaBtn = nullptr;
    QLabel* m_bridgeHintLabel = nullptr;
    QSpinBox* m_internalPortSpin = nullptr;
    QCheckBox* m_cableConnectedCheck = nullptr;

    // QMP & Advanced
    QSpinBox* m_qmpPortSpin = nullptr;
    QLineEdit* m_extraArgsEdit = nullptr;
};

} // namespace qemubox
