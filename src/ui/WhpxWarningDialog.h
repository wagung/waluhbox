#pragma once

#include "core/WhpxChecker.h"

#include <QDialog>

class QLabel;
class QTextBrowser;
class QPushButton;

namespace qemubox {

class WhpxWarningDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        StartupEnforcement,   // Shown on startup when WHPX is inactive
        LaunchBlocker         // Shown when user tries to Start a VM without WHPX
    };

    explicit WhpxWarningDialog(const WhpxStatus& initialStatus, Mode mode, QWidget* parent = nullptr);

    bool isWhpxNowReady() const { return m_status.ready; }
    const WhpxStatus& latestStatus() const { return m_status; }

private slots:
    void onEnableWhpxClicked();
    void onOpenFeaturesClicked();
    void onRecheckClicked();

private:
    void refreshUi();

    WhpxStatus m_status;
    Mode m_mode;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QTextBrowser* m_detailsView = nullptr;
    QPushButton* m_enableBtn = nullptr;
    QPushButton* m_featuresBtn = nullptr;
    QPushButton* m_recheckBtn = nullptr;
    QPushButton* m_closeBtn = nullptr;
};

} // namespace qemubox
