#pragma once

#include <QPixmap>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace qemubox {

class VmInstance;

class VmPreviewWidget : public QWidget {
    Q_OBJECT

public:
    explicit VmPreviewWidget(QWidget* parent = nullptr);

    void setVmInstance(VmInstance* instance);
    void updatePreview(const QPixmap& pixmap);
    void refreshState();

signals:
    void openConsoleRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private slots:
    void onRateChanged(int index);
    void onRefreshClicked();

private:
    void renderScreen();

    VmInstance* m_vm = nullptr;
    QPixmap m_currentPixmap;

    QLabel* m_headerLabel = nullptr;
    QLabel* m_liveBadge = nullptr;
    QLabel* m_screenLabel = nullptr;
    QComboBox* m_rateCombo = nullptr;
    QPushButton* m_refreshBtn = nullptr;
};

} // namespace qemubox
