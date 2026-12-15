#include "ui/settings/GeneralPage.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>

#include <algorithm>

GeneralPage::GeneralPage(QWidget* parent)
    : SettingsPage(parent)
{
    QGroupBox* group = new QGroupBox("General", this);
    QVBoxLayout* layout = new QVBoxLayout(group);

    bindFlag(layout, &DLSSSettings::enableNVAPI,
             "Enable NVAPI",
             "NVIDIA API support in Proton (dxvk-nvapi).\n\n"
             "Required for DLSS and other NVIDIA features to work. "
             "dxvk-nvapi translates NVIDIA-specific DirectX calls to Vulkan.\n\n"
             "Current Proton versions enable it on NVIDIA GPUs by default, so nothing "
             "is written while this is checked. Unchecking it sets PROTON_DISABLE_NVAPI=1.\n\n"
             "Recommended: Enabled for all NVIDIA GPU users.",
             "PROTON_DISABLE_NVAPI");

    bindFlag(layout, &DLSSSettings::enableNGXUpdater,
             "Enable NGX Updater (PROTON_ENABLE_NGX_UPDATER)",
             "Allow NVIDIA NGX to automatically update DLSS DLLs.\n\n"
             "When enabled, NGX can download newer DLSS versions from NVIDIA servers. "
             "This may improve quality and performance in some games.\n\n"
             "GE-Proton 11-13 and Proton-CachyOS 11.0-20261203 and newer also turn on "
             "the Super Resolution, Ray Reconstruction and Frame Generation overrides "
             "with it — unless the DLSS overrides here are set, then only those apply.\n\n"
             "Requires: NVIDIA driver 620 or newer (nvngx_update.exe).\n\n"
             "Note: Requires internet connection and may increase loading times.",
             "PROTON_ENABLE_NGX_UPDATER");

    // Driver level — stays live on a native game.
    bindFlag(layout, &DLSSSettings::enablePrimeRenderOffload,
             "Use NVIDIA GPU (PRIME Render Offload)",
             "Render this game on the NVIDIA dGPU instead of the integrated GPU.\n\n"
             "For hybrid-graphics systems (e.g. laptops with Intel/AMD iGPU + NVIDIA "
             "dGPU) where the iGPU is the primary GPU. Not needed when the NVIDIA "
             "GPU is the only or primary GPU — some distros configure this "
             "automatically.\n\n"
             "Sets __NV_PRIME_RENDER_OFFLOAD=1, __GLX_VENDOR_LIBRARY_NAME=nvidia "
             "and __VK_LAYER_NV_optimus=NVIDIA_only (works on any distro, no "
             "hard-coded driver paths).",
             "__NV_PRIME_RENDER_OFFLOAD");

    bindFlag(layout, &DLSSSettings::enableReflex,
             "Enable Reflex (DXVK_NVAPI_VKREFLEX)",
             "Enable NVIDIA Reflex for Vulkan games via DXVK-NVAPI's Reflex layer.\n\n"
             "Reduces input latency and is the recommended companion to Frame Generation "
             "and Smooth Motion. Needed for Reflex in native Vulkan titles "
             "(e.g. Portal RTX, Path of Exile).\n\n"
             "The layer has to be installed separately. With NVIDIA driver 615 or newer "
             "and DXVK-NVAPI 0.9.3 (GE-Proton 11-12, Proton 11.0-3, Proton-CachyOS "
             "11.0-20261005 and newer) "
             "Reflex works without it and this switch is not needed.\n\n"
             "Sets DXVK_NVAPI_VKREFLEX=1.",
             "DXVK_NVAPI_VKREFLEX");

    bindFlag(layout, &DLSSSettings::enableVkd3dLowLatency,
             "VKD3D Low Latency (PROTON_VKD3D_LOWLATENCY)",
             "Enable low-latency frame pacing in VKD3D-Proton for DirectX 12 games.\n\n"
             "Hardware-agnostic and natively implements the NVIDIA Reflex API, "
             "reducing input latency in DX12 titles. The DX12 counterpart to the "
             "Reflex option above.\n\n"
             "Requires: Proton-CachyOS 11.0-20260703 or newer.\n\n"
             "Sets PROTON_VKD3D_LOWLATENCY=1.",
             "PROTON_VKD3D_LOWLATENCY");

    // A row widget, so the label greys out with the combo on a native game.
    QWidget* heapRow = new QWidget(this);
    QHBoxLayout* heapLayout = new QHBoxLayout(heapRow);
    heapLayout->setContentsMargins(0, 0, 0, 0);
    heapLayout->addWidget(new QLabel("VKD3D Descriptor Heap:", heapRow));
    m_descriptorHeap = new QComboBox(heapRow);
    m_descriptorHeap->addItem("vkd3d-proton default", QStringLiteral("default"));
    m_descriptorHeap->addItem("Force on (descriptor_heap / PROTON_VKD3D_DESCRIPTOR_HEAP)",
                              QStringLiteral("on"));
    m_descriptorHeap->addItem("Off (no_descriptor_heap, vkd3d-proton 3.2+)",
                              QStringLiteral("off"));
    m_descriptorHeap->setToolTip(
        "vkd3d-proton's VK_EXT_descriptor_heap path for DirectX 12 games.\n\n"
        "It can improve performance and frame pacing, but crashes some games — "
        "test per game.\n\n"
        "• Before vkd3d-proton 3.2 it is opt-in: 'Force on' sets "
        "VKD3D_CONFIG=descriptor_heap (Proton-CachyOS before 11.0-20261203, "
        "GE-Proton up to 11-12).\n"
        "• From vkd3d-proton 3.2 (GE-Proton 11-13, Proton-CachyOS 11.0-20261203 and "
        "newer, Proton Experimental) it is on by default: 'Off' sets "
        "VKD3D_CONFIG=no_descriptor_heap for a game that crashes with it.\n"
        "• GE-Proton 11-19 and newer turn it off again on NVIDIA's driver, where it "
        "shows a black scene with only the HUD in some games (vkd3d-proton#2872). "
        "'Force on' also sets PROTON_VKD3D_DESCRIPTOR_HEAP=1, which keeps it on there.\n\n"
        "Requires: NVIDIA driver 595.44.02 or newer.");
    heapLayout->addWidget(m_descriptorHeap, 1);
    layout->addWidget(heapRow);
    gate(heapRow, "VKD3D_CONFIG");
    connect(m_descriptorHeap, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsPage::changed);

    bindFlag(layout, &DLSSSettings::enableD3D12ShaderExtensions,
             "D3D12 NVIDIA Shader Extensions (experimental)",
             "Let DirectX 12 games use NVIDIA's shader extensions — today that means "
             "Shader Execution Reordering (SER), which speeds up ray and path tracing.\n\n"
             "Benefits e.g. Alan Wake 2, Cyberpunk 2077 (with some known issues) and many "
             "Unreal Engine 5 titles such as Black Myth: Wukong. Experimental — DXVK-NVAPI "
             "describes it as a troubleshooting tweak, so test per game.\n\n"
             "Requires: DXVK-NVAPI 0.9.2 and vkd3d-proton 3.0.1 (Valve Proton 11.0-2, "
             "current Proton-CachyOS / GE-Proton).\n\n"
             "Sets DXVK_NVAPI_D3D12_NV_SHADER_EXTN=1.",
             "DXVK_NVAPI_D3D12_NV_SHADER_EXTN");

    bindFlag(layout, &DLSSSettings::showIndicator,
             "Show DLSS Indicator (PROTON_DLSS_INDICATOR)",
             "Display an on-screen DLSS status indicator in-game.\n\n"
             "Shows which DLSS features are active (SR/RR/FG) and their settings. "
             "Useful for verifying that your settings are being applied correctly.\n\n"
             "The indicator appears as an overlay in the corner of the screen.",
             "PROTON_DLSS_INDICATOR");

    pageLayout()->addWidget(group);
}

void GeneralPage::load(const DLSSSettings& settings)
{
    SettingsPage::load(settings);
    // The opt-out wins if a profile ever has both, as in the launch string.
    const QString heap = settings.disableVkd3dDescriptorHeap ? QStringLiteral("off")
                       : settings.enableVkd3dDescriptorHeap  ? QStringLiteral("on")
                                                             : QStringLiteral("default");
    m_descriptorHeap->setCurrentIndex(std::max(0, m_descriptorHeap->findData(heap)));
}

void GeneralPage::store(DLSSSettings& settings) const
{
    SettingsPage::store(settings);
    const QString heap = m_descriptorHeap->currentData().toString();
    settings.enableVkd3dDescriptorHeap = (heap == QLatin1String("on"));
    settings.disableVkd3dDescriptorHeap = (heap == QLatin1String("off"));
}
