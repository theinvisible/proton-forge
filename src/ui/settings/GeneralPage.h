#ifndef GENERALPAGE_H
#define GENERALPAGE_H

#include <QComboBox>

#include "ui/settings/SettingsPage.h"

// General tab: NVAPI, PRIME offload, latency, the vkd3d/DXVK-NVAPI switches.
class GeneralPage : public SettingsPage {
    Q_OBJECT

public:
    explicit GeneralPage(QWidget* parent = nullptr);

    void load(const DLSSSettings& settings) override;
    void store(DLSSSettings& settings) const override;

private:
    // vkd3d-proton descriptor heap: default / force on (before 3.2) / off
    // (3.2+). One combo for the two DLSSSettings booleans, as with NTSync.
    QComboBox* m_descriptorHeap;
};

#endif // GENERALPAGE_H
