#include "EnvBuilder.h"
#include "utils/HostEnvironment.h"
#include <QHash>
#include <QRegularExpression>

#include <vector>

namespace {

// Every variable ProtonForge writes, in the order it writes them, with the
// layer that reads it — see EnvBuilder::VarScope for what the two scopes mean
// and why the distinction matters. The order is part of the contract: Steam
// keeps the string that was written, and reordering would make every
// configured game look out of date (emissionOrderIsStable pins it).
//
// `flag` marks a plain switch: one variable, "1" when the field is set, read
// back as on unless "0". Those need nothing beyond their row here — emitting,
// parsing and the import reset all loop over this table. Rows without a flag
// are produced and parsed by hand in managedEnv() and applyKnownEnvVar().
//
// The judgement calls are the Any entries that are not the PRIME trio:
//   NVPRESENT_ENABLE_SMOOTH_MOTION  the driver's own present-time interpolation,
//                                   below the API a game uses, so not Wine-bound
//   NVPRESENT_QUEUE_FAMILY          the same driver layer's choice of present
//                                   queue (graphics instead of its own)
//   ENABLE_HDR_WSI                  a Vulkan implicit layer, loaded by the loader
//                                   for any Vulkan client, native included
//   MANGOHUD                        likewise an implicit layer (plus a wrapper)
// Everything else names a component that only exists inside a Proton prefix:
// the Proton script itself (PROTON_*), DXVK (DXVK_*), vkd3d-proton (VKD3D_*)
// and DXVK-NVAPI (DXVK_NVAPI_*), which is what carries the DLSS overrides.
struct VarSpec {
    const char* name;
    EnvBuilder::VarScope scope;
    bool DLSSSettings::* flag = nullptr;
};

const std::vector<VarSpec>& varSpecs()
{
    using S = DLSSSettings;
    constexpr auto Any = EnvBuilder::VarScope::Any;
    constexpr auto Proton = EnvBuilder::VarScope::ProtonOnly;
    static const std::vector<VarSpec> table = {
        // PRIME render offload for hybrid iGPU+dGPU systems — driver level.
        {"__NV_PRIME_RENDER_OFFLOAD",       Any},
        {"__GLX_VENDOR_LIBRARY_NAME",       Any},
        {"__VK_LAYER_NV_optimus",           Any},

        // NVAPI, DLSS plumbing and latency.
        {"PROTON_DISABLE_NVAPI",            Proton},
        {"PROTON_ENABLE_NGX_UPDATER",       Proton, &S::enableNGXUpdater},
        {"DXVK_NVAPI_VKREFLEX",             Proton, &S::enableReflex},
        {"DXVK_NVAPI_D3D12_NV_SHADER_EXTN", Proton, &S::enableD3D12ShaderExtensions},
        {"PROTON_VKD3D_LOWLATENCY",         Proton, &S::enableVkd3dLowLatency},
        {"VKD3D_CONFIG",                    Proton},
        {"PROTON_VKD3D_DESCRIPTOR_HEAP",    Proton},
        {"PROTON_DLSS_UPGRADE",             Proton},
        {"PROTON_STREAMLINE_UPGRADE",       Proton, &S::protonStreamlineUpgrade},
        {"PROTON_DLSS_INDICATOR",           Proton, &S::showIndicator},
        // Every DLSS SR/RR/FG override travels in this one variable.
        {"DXVK_NVAPI_DRS_SETTINGS",         Proton},

        // Smooth Motion and the frame cap.
        {"NVPRESENT_ENABLE_SMOOTH_MOTION",  Any,    &S::enableSmoothMotion},
        {"NVPRESENT_QUEUE_FAMILY",          Any},
        {"DXVK_CONFIG",                     Proton},
        {"VKD3D_FRAME_RATE",                Proton},

        // HDR.
        {"PROTON_ENABLE_WAYLAND",           Proton, &S::enableProtonWayland},
        {"PROTON_ENABLE_HDR",               Proton},
        {"DXVK_HDR",                        Proton},
        {"PROTON_FORCE_HDR",                Proton, &S::forceProtonHDR},
        {"ENABLE_HDR_WSI",                  Any,    &S::enableHDRWSI},
        {"DXVK_NO_HDR",                     Proton, &S::disableAutoHDR},

        // Proton tweaks.
        {"PROTON_USE_NTSYNC",               Proton, &S::protonUseNTSync},
        {"PROTON_NO_NTSYNC",                Proton, &S::protonDisableNTSync},
        {"PROTON_USE_D7VK",                 Proton},
        {"PROTON_D7VK_DDRAW",               Proton},
        {"PROTON_LOG",                      Proton, &S::protonLog},

        // Controller input — hand-written, see applyKnownEnvVar() for why.
        {"PROTON_NO_STEAMINPUT",            Proton},
        {"PROTON_PREFER_SDL",               Proton},

        {"MANGOHUD",                        Any},
    };
    return table;
}

const VarSpec* findSpec(const QString& name)
{
    for (const VarSpec& spec : varSpecs()) {
        if (name == QLatin1String(spec.name)) return &spec;
    }
    return nullptr;
}

// Splits a launch-options string into whitespace-separated tokens. The
// DXVK_NVAPI_DRS_SETTINGS value is comma-joined (no spaces), so plain
// whitespace splitting is safe. Quoted values containing spaces are not
// handled (rare in Steam launch options) — a known v1 limitation.
QStringList tokenize(const QString& s)
{
    static const QRegularExpression ws("\\s+");
    return s.split(ws, Qt::SkipEmptyParts);
}

// Removes one pair of surrounding quotes from an env-var value. Steam launch
// options are often written shell-style (KEY="a,b,c"); the quotes are not part
// of the value and would break sub-key parsing (e.g. DXVK_NVAPI_DRS_SETTINGS).
QString stripQuotes(const QString& v)
{
    if (v.length() >= 2 && ((v.startsWith('"') && v.endsWith('"')) ||
                            (v.startsWith('\'') && v.endsWith('\'')))) {
        return v.mid(1, v.length() - 2);
    }
    return v;
}

// The user's custom launch parameters, split the way Steam will run them.
//
// With "%command%": KEY=VALUE tokens in front of it are environment, any other
// token in front is a wrapper command (gamemoderun, strangle 60, …), and
// everything after it is a game argument.
//
// Without it, Steam appends the whole string to the game's command line — so
// "-novid -console" is two game arguments, not something to run. ProtonForge
// has always also accepted a bare "FOO=1" there as an environment variable,
// and keeps doing so for the KEY=VALUE tokens at the start; from the first
// token that is not one, the rest are game arguments.
struct CustomParts {
    QStringList env;
    QStringList wrapper;
    QStringList args;
};

bool isAssignment(const QString& token)
{
    return token.indexOf('=') > 0;
}

CustomParts splitCustom(const QString& custom)
{
    CustomParts parts;
    const QStringList tokens = tokenize(custom);
    const bool hasCommand = tokens.contains(QStringLiteral("%command%"));

    bool afterCommand = false;
    for (const QString& token : tokens) {
        if (hasCommand) {
            if (token == QLatin1String("%command%")) {
                afterCommand = true;
            } else if (afterCommand) {
                parts.args << token;
            } else if (isAssignment(token)) {
                parts.env << token;
            } else {
                parts.wrapper << token;
            }
        } else if (parts.args.isEmpty() && isAssignment(token)) {
            parts.env << token;
        } else {
            parts.args << token;
        }
    }
    return parts;
}

// Joins the VKD3D_CONFIG flags ProtonForge manages (descriptor_heap before
// vkd3d-proton 3.2, no_descriptor_heap from it — "force on" from 3.2 is
// PROTON_VKD3D_DESCRIPTOR_HEAP, see managedEnv()) with any foreign flags
// round-tripped through vkd3dConfigExtra, so both survive. The opt-out wins if
// a hand-edited profile ever has both.
QString vkd3dConfigValue(const DLSSSettings& s)
{
    QStringList flags;
    if (s.disableVkd3dDescriptorHeap) {
        flags << "no_descriptor_heap";
    } else if (s.enableVkd3dDescriptorHeap) {
        flags << "descriptor_heap";
    }
    if (!s.vkd3dConfigExtra.isEmpty()) {
        flags << s.vkd3dConfigExtra;
    }
    return flags.join(',');
}

// DXVK_CONFIG, the same way: the frame cap ProtonForge manages, then whatever
// foreign options were round-tripped through dxvkConfigExtra. DXVK 3.0 removed
// DXVK_FRAME_RATE; dxvk.maxFrameRate is what it reads instead, and Proton's
// own script appends to this variable with ';' as well.
QString dxvkConfigValue(const DLSSSettings& s)
{
    QStringList options;
    if (s.enableFrameRateLimit && s.targetFrameRate > 0) {
        options << QString("dxvk.maxFrameRate=%1").arg(s.targetFrameRate);
    }
    if (!s.dxvkConfigExtra.isEmpty()) {
        options << s.dxvkConfigExtra;
    }
    return options.join(';');
}

// PROTON_DLSS_UPGRADE takes "1" (newest) or a DLSS version to pin, e.g.
// "310.9.1". Anything that does not look like a version falls back to "1".
bool isDlssVersion(const QString& v)
{
    static const QRegularExpression re(R"(^\d+(\.\d+){1,3}$)");
    return re.match(v).hasMatch();
}

QString joinNonEmpty(const QString& a, const QString& b, QChar sep)
{
    if (a.isEmpty()) return b;
    if (b.isEmpty()) return a;
    return a + sep + b;
}

// Every variable ProtonForge sets for `s`, in emission order — the single list
// both buildLaunchOptions() and buildEnvironment() write out, so the Steam
// string and a direct launch cannot drift apart.
//
// `customEnv` is the KEY=VALUE part of the user's custom parameters. A
// DXVK_CONFIG, VKD3D_CONFIG or DXVK_NVAPI_DRS_SETTINGS in it is merged into
// ours and removed from it: both builders put custom variables last, and the
// later assignment wins, so left alone it would silently replace the frame
// cap, descriptor_heap or every DLSS override.
QList<QPair<QString, QString>> managedEnv(const DLSSSettings& s, QStringList& customEnv)
{
    QString customDxvk, customVkd3d, customDrs;
    for (auto it = customEnv.begin(); it != customEnv.end();) {
        const int eq = it->indexOf('=');
        const QString key = it->left(eq);
        QString* into = key == QLatin1String("DXVK_CONFIG")             ? &customDxvk
                      : key == QLatin1String("VKD3D_CONFIG")            ? &customVkd3d
                      : key == QLatin1String("DXVK_NVAPI_DRS_SETTINGS") ? &customDrs
                                                                        : nullptr;
        if (into) {
            *into = joinNonEmpty(*into, stripQuotes(it->mid(eq + 1)),
                                 into == &customDxvk ? ';' : ',');
            it = customEnv.erase(it);
        } else {
            ++it;
        }
    }

    // The hand-written variables, by name; the loop at the end emits them
    // together with the plain switches, in varSpecs() order.
    QHash<QString, QString> values;
    const auto set = [&values](const char* key, const QString& value) {
        Q_ASSERT_X(findSpec(QLatin1String(key)), "managedEnv",
                   "variable missing from varSpecs() — it would never be written");
        values.insert(QString::fromLatin1(key), value);
    };
    const QString one = QStringLiteral("1");

    // PRIME render offload for hybrid iGPU+dGPU systems. Deliberately the
    // portable NVIDIA-recommended trio — no distro-specific ICD path.
    if (s.enablePrimeRenderOffload) {
        set("__NV_PRIME_RENDER_OFFLOAD", one);
        set("__GLX_VENDOR_LIBRARY_NAME", QStringLiteral("nvidia"));
        set("__VK_LAYER_NV_optimus", QStringLiteral("NVIDIA_only"));
    }

    // NVAPI is on by default in every current Proton; PROTON_ENABLE_NVAPI is
    // read by none of them any more. Only turning it off needs saying, and
    // PROTON_DISABLE_NVAPI is read by Valve's Proton 11, Proton-CachyOS and
    // GE-Proton (10-25 onward).
    if (!s.enableNVAPI) set("PROTON_DISABLE_NVAPI", one);

    const QString vkd3dConfig = joinNonEmpty(vkd3dConfigValue(s), customVkd3d, ',');
    if (!vkd3dConfig.isEmpty()) set("VKD3D_CONFIG", vkd3dConfig);
    // vkd3d-proton 3.2 made the heap the default and stopped reading
    // descriptor_heap; GE-Proton 11-19 then turned it off again on NVIDIA's
    // driver (vkd3d-proton#2872) unless PROTON_VKD3D_DESCRIPTOR_HEAP=1. Both
    // names, so "force on" holds on whichever vkd3d-proton the game gets.
    if (s.enableVkd3dDescriptorHeap && !s.disableVkd3dDescriptorHeap)
        set("PROTON_VKD3D_DESCRIPTOR_HEAP", one);

    if (s.dlssUpgrade)
        set("PROTON_DLSS_UPGRADE", isDlssVersion(s.dlssVersion) ? s.dlssVersion : one);

    // Custom entries last: DXVK-NVAPI lets the later of two equal keys win.
    const QString drs = joinNonEmpty(EnvBuilder::buildDRSSettings(s), customDrs, ',');
    if (!drs.isEmpty()) set("DXVK_NVAPI_DRS_SETTINGS", drs);

    // Present on the graphics queue so third-party overlays see the frames;
    // meaningless without Smooth Motion, so only written alongside it.
    if (s.enableSmoothMotion && s.smoothMotionGraphicsQueue) set("NVPRESENT_QUEUE_FAMILY", one);

    // Frame rate limit: DXVK (D3D8-11) through DXVK_CONFIG, vkd3d-proton
    // (D3D12) through its own variable, which it still reads.
    const QString dxvkConfig = joinNonEmpty(dxvkConfigValue(s), customDxvk, ';');
    if (!dxvkConfig.isEmpty()) set("DXVK_CONFIG", dxvkConfig);
    if (s.enableFrameRateLimit && s.targetFrameRate > 0)
        set("VKD3D_FRAME_RATE", QString::number(s.targetFrameRate));

    // HDR. GE-Proton reads PROTON_ENABLE_HDR (and sets DXVK_HDR from it);
    // Proton-CachyOS retired that variable and wants DXVK_HDR itself. Both are
    // harmless where unread, and the string has to work with whichever Proton
    // Steam ends up running.
    if (s.enableProtonHDR) {
        set("PROTON_ENABLE_HDR", one);
        set("DXVK_HDR", one);
    }

    // d7vk: GE-Proton's name and Proton-CachyOS's name for the same switch.
    // (NTSync is a pair of plain switches: opt-in up to Proton 10, opt-out
    // from 11, where it is on by default.)
    if (s.protonUseD7VK) {
        set("PROTON_USE_D7VK", one);
        set("PROTON_D7VK_DDRAW", one);
    }

    if (s.protonNoSteamInput) set("PROTON_NO_STEAMINPUT", one);
    if (s.protonPreferSdl) set("PROTON_PREFER_SDL", one);

    if (s.enableMangoHud) set("MANGOHUD", one);

    QList<QPair<QString, QString>> env;
    for (const VarSpec& spec : varSpecs()) {
        const QString name = QString::fromLatin1(spec.name);
        if (spec.flag) {
            if (s.*spec.flag) env.append({name, one});
        } else if (values.contains(name)) {
            env.append({name, values.value(name)});
        }
    }
    return env;
}

// A value as it has to appear in a launch-options string, which Steam hands
// to a shell: ';' would end the command there. Whitespace is deliberately not
// handled — tokenize() is not quote-aware, so a quoted value with spaces would
// not survive the way back anyway.
QString shellValue(const QString& value)
{
    static const QRegularExpression needsQuotes(R"([;&|<>()$`])");
    return value.contains(needsQuotes) ? '"' + value + '"' : value;
}

// Returns the canonical-cased entry from `options` matching `value`
// case-insensitively, or `value` unchanged if there is no match (so custom
// values survive). buildDRSSettings lowercases mode values, so the reverse
// path needs this to restore the combo-box data values (e.g. "quality" ->
// "QUALITY").
QString canonicalize(const QString& value, const QStringList& options)
{
    for (const QString& opt : options) {
        if (opt.compare(value, Qt::CaseInsensitive) == 0)
            return opt;
    }
    return value;
}

// Applies one sub-key from a DXVK_NVAPI_DRS_SETTINGS value to settings.
// Returns false for one there is no field for. DXVK-NVAPI ignores the case of
// the key, and its wiki writes them in lower case.
bool applyDrsSubKey(DLSSSettings& s, const QString& rawKey, const QString& value)
{
    const QString key = rawKey.toUpper();
    if (key == "NGX_DLSS_SR_OVERRIDE") {
        s.srOverride = (value.compare("on", Qt::CaseInsensitive) == 0);
    } else if (key == "NGX_DLSS_SR_MODE") {
        s.srMode = canonicalize(value, DLSSSettings::availableSRModes());
    } else if (key == "NGX_DLSS_SR_OVERRIDE_RENDER_PRESET_SELECTION") {
        s.srPreset = canonicalize(value, DLSSSettings::availablePresets());
    } else if (key == "NGX_DLSS_SR_OVERRIDE_SCALING_RATIO") {
        s.srScalingRatio = value.toInt();
    } else if (key == "NGX_DLSS_RR_OVERRIDE") {
        s.rrOverride = (value.compare("on", Qt::CaseInsensitive) == 0);
    } else if (key == "NGX_DLSS_RR_MODE") {
        s.rrMode = canonicalize(value, DLSSSettings::availableRRModes());
    } else if (key == "NGX_DLSS_RR_OVERRIDE_RENDER_PRESET_SELECTION") {
        s.rrPreset = canonicalize(value, DLSSSettings::availableRRPresets());
    } else if (key == "NGX_DLSS_RR_OVERRIDE_SCALING_RATIO") {
        s.rrScalingRatio = value.toInt();
    } else if (key == "NGX_DLSS_FG_OVERRIDE") {
        s.fgOverride = (value.compare("on", Qt::CaseInsensitive) == 0);
    } else if (key == "NGX_DLSSG_MULTI_FRAME_COUNT") {
        s.fgMultiFrameCount = value.toInt();
    } else if (key == "NGX_DLSSG_MODE") {
        s.fgMode = canonicalize(value, DLSSSettings::availableFGModes());
    } else if (key == "NGX_DLSS_FG_OVERRIDE_RENDER_PRESET_SELECTION") {
        s.fgPreset = canonicalize(value, DLSSSettings::availableFGPresets());
    } else if (key == "NGX_DLSSG_DYNAMIC_TARGET_FRAME_RATE") {
        s.fgDynamicTargetFps = value.toInt();
    } else if (key == "NGX_DLSSG_DYNAMIC_MULTI_FRAME_COUNT_MAX") {
        s.fgDynamicMaxCount = value.toInt();
    } else {
        // SL_DLSS_OVERRIDE=on has no field: buildDRSSettings derives it from
        // the three overrides, so dropping it loses nothing. Any other value
        // is the user's own.
        return key == "SL_DLSS_OVERRIDE" && value.compare("on", Qt::CaseInsensitive) == 0;
    }
    return true;
}

// Applies a single KEY=VALUE token. Returns true if the key is one ProtonForge
// manages (and thus should NOT be preserved as a custom param). Keep this in
// sync with buildLaunchOptions / buildEnvironment.
bool applyKnownEnvVar(DLSSSettings& s, const QString& key, const QString& value)
{
    // The plain switches from varSpecs(): on unless "0".
    if (const VarSpec* spec = findSpec(key); spec && spec->flag) {
        s.*spec->flag = (value != "0");
        return true;
    }

    // NVAPI is on unless something turns it off. PROTON_ENABLE_NVAPI=1 is a
    // relic: consumed (so the next write drops it) but it changes nothing,
    // and it cannot override a PROTON_DISABLE_NVAPI=1 elsewhere in the string.
    if (key == "PROTON_ENABLE_NVAPI") { if (value == "0") s.enableNVAPI = false; return true; }
    if (key == "PROTON_DISABLE_NVAPI") { if (value != "0") s.enableNVAPI = false; return true; }
    if (key == "__NV_PRIME_RENDER_OFFLOAD") { s.enablePrimeRenderOffload = (value != "0"); return true; }
    if (key == "PROTON_DLSS_UPGRADE") {
        s.dlssUpgrade = (value != "0");
        s.dlssVersion = isDlssVersion(value) ? value : QString();
        return true;
    }
    // Only 1 (graphics queue) is documented; anything else is the user's own
    // and stays in the custom params.
    if (key == "NVPRESENT_QUEUE_FAMILY" && value == "1") { s.smoothMotionGraphicsQueue = true; return true; }
    // Controller input. "=0" is not the same as absent here, so it is not
    // consumed: PROTON_PREFER_SDL=0 overrides a protonfix that turns SDL on
    // for a game, and GE-Proton reads PROTON_NO_STEAMINPUT=0 under Wayland as
    // "keep Steam Input". PROTON_USE_SDL is GE's alias for PREFER_SDL and is
    // written back under the documented name.
    if (key == "PROTON_NO_STEAMINPUT" && value != "0") { s.protonNoSteamInput = true; return true; }
    if ((key == "PROTON_PREFER_SDL" || key == "PROTON_USE_SDL") && value != "0") {
        s.protonPreferSdl = true;
        return true;
    }
    if (key == "PROTON_ENABLE_HDR") { s.enableProtonHDR = (value != "0"); return true; }
    // DXVK_HDR=1 alone is how Proton-CachyOS users switch HDR on. An explicit
    // DXVK_HDR=0 is not ours to model and stays a custom parameter.
    if (key == "DXVK_HDR") {
        if (value == "0") return false;
        s.enableProtonHDR = true;
        return true;
    }
    if (key == "PROTON_USE_D7VK" || key == "PROTON_D7VK_DDRAW") {
        if (value != "0") s.protonUseD7VK = true;
        return true;
    }
    if (key == "MANGOHUD") { s.enableMangoHud = (value != "0"); return true; }
    // GE-Proton's switch for the heap on NVIDIA; written alongside
    // VKD3D_CONFIG=descriptor_heap, and alone it means the same.
    if (key == "PROTON_VKD3D_DESCRIPTOR_HEAP") {
        if (value != "0") s.enableVkd3dDescriptorHeap = true;
        return true;
    }
    // DXVK covers D3D8-11, VKD3D covers D3D12 — both map onto the same
    // frame-rate-limit setting and are emitted together. DXVK_FRAME_RATE is
    // what DXVK read before 3.0; still understood, so old strings migrate to
    // DXVK_CONFIG on the next write.
    if (key == "DXVK_FRAME_RATE" || key == "VKD3D_FRAME_RATE") {
        s.enableFrameRateLimit = true;
        s.targetFrameRate = value.toInt();
        return true;
    }
    if (key == "DXVK_CONFIG") {
        QStringList rest;
        for (const QString& option : value.split(';', Qt::SkipEmptyParts)) {
            const QString o = option.trimmed();
            const int eq = o.indexOf('=');
            const QString name = o.left(eq).trimmed();
            const int fps = eq > 0 ? o.mid(eq + 1).trimmed().toInt() : 0;
            if (name.compare("dxvk.maxFrameRate", Qt::CaseInsensitive) == 0 && fps > 0) {
                s.enableFrameRateLimit = true;
                s.targetFrameRate = fps;
            } else if (!o.isEmpty()) {
                rest << o;
            }
        }
        s.dxvkConfigExtra = joinNonEmpty(s.dxvkConfigExtra, rest.join(';'), ';');
        return true;
    }
    if (key == "VKD3D_CONFIG") {
        QStringList rest;
        const QStringList flags = value.split(',', Qt::SkipEmptyParts);
        for (const QString& flag : flags) {
            const QString f = flag.trimmed();
            if (f.compare("descriptor_heap", Qt::CaseInsensitive) == 0) {
                s.enableVkd3dDescriptorHeap = true;
            } else if (f.compare("no_descriptor_heap", Qt::CaseInsensitive) == 0) {
                s.disableVkd3dDescriptorHeap = true;
            } else if (!f.isEmpty()) {
                rest << f;
            }
        }
        s.vkd3dConfigExtra = rest.join(',');
        return true;
    }
    if (key == "DXVK_NVAPI_DRS_SETTINGS") {
        QStringList rest;
        const QStringList parts = value.split(',', Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            const int eq = part.indexOf('=');
            if (eq > 0 && !applyDrsSubKey(s, part.left(eq), part.mid(eq + 1)))
                rest << part;
        }
        s.drsSettingsExtra = joinNonEmpty(s.drsSettingsExtra, rest.join(','), ',');
        return true;
    }
    return false;
}
} // namespace

void EnvBuilder::addEnvVar(QStringList& vars, const QString& key, const QString& value)
{
    if (!value.isEmpty()) {
        vars << QString("%1=%2").arg(key, value);
    }
}

void EnvBuilder::addEnvVar(QStringList& vars, const QString& key, int value)
{
    vars << QString("%1=%2").arg(key).arg(value);
}

void EnvBuilder::addEnvVar(QStringList& vars, const QString& key, bool value)
{
    vars << QString("%1=%2").arg(key).arg(value ? "1" : "0");
}

EnvBuilder::VarScope EnvBuilder::scopeOf(const QString& key)
{
    const VarSpec* spec = findSpec(key);
    return spec ? spec->scope : VarScope::Any;
}

QStringList EnvBuilder::managedVars()
{
    QStringList keys;
    for (const VarSpec& spec : varSpecs()) keys << QString::fromLatin1(spec.name);
    keys.sort();
    return keys;
}

QStringList EnvBuilder::plainSwitchVars()
{
    QStringList keys;
    for (const VarSpec& spec : varSpecs()) {
        if (spec.flag) keys << QString::fromLatin1(spec.name);
    }
    return keys;
}

QString EnvBuilder::buildDRSSettings(const DLSSSettings& settings)
{
    QStringList drsSettings;

    // Super Resolution settings
    if (settings.srOverride) {
        drsSettings << "NGX_DLSS_SR_OVERRIDE=on";

        if (!settings.srMode.isEmpty()) {
            drsSettings << QString("NGX_DLSS_SR_MODE=%1").arg(settings.srMode.toLower());
        }

        if (!settings.srPreset.isEmpty()) {
            drsSettings << QString("NGX_DLSS_SR_OVERRIDE_RENDER_PRESET_SELECTION=%1").arg(settings.srPreset);
        }

        // Only CUSTOM reads the ratio (DXVK-NVAPI wiki, "Override DLSS-SR scaling
        // ratio"), and the driver takes 33-100.
        if (DLSSSettings::isCustomMode(settings.srMode) &&
            settings.srScalingRatio >= 33 && settings.srScalingRatio <= 100) {
            drsSettings << QString("NGX_DLSS_SR_OVERRIDE_SCALING_RATIO=%1").arg(settings.srScalingRatio);
        }
    }

    // Ray Reconstruction settings
    if (settings.rrOverride) {
        drsSettings << "NGX_DLSS_RR_OVERRIDE=on";

        if (!settings.rrMode.isEmpty()) {
            drsSettings << QString("NGX_DLSS_RR_MODE=%1").arg(settings.rrMode.toLower());
        }

        if (!settings.rrPreset.isEmpty()) {
            drsSettings << QString("NGX_DLSS_RR_OVERRIDE_RENDER_PRESET_SELECTION=%1").arg(settings.rrPreset);
        }

        if (DLSSSettings::isCustomMode(settings.rrMode) &&
            settings.rrScalingRatio >= 33 && settings.rrScalingRatio <= 100) {
            drsSettings << QString("NGX_DLSS_RR_OVERRIDE_SCALING_RATIO=%1").arg(settings.rrScalingRatio);
        }
    }

    // Frame Generation settings
    if (settings.fgOverride) {
        drsSettings << "NGX_DLSS_FG_OVERRIDE=on";

        if (settings.fgMultiFrameCount > 0) {
            drsSettings << QString("NGX_DLSSG_MULTI_FRAME_COUNT=%1").arg(settings.fgMultiFrameCount);
        }

        if (!settings.fgMode.isEmpty()) {
            drsSettings << QString("NGX_DLSSG_MODE=%1").arg(settings.fgMode.toLower());
        }

        if (!settings.fgPreset.isEmpty()) {
            drsSettings << QString("NGX_DLSS_FG_OVERRIDE_RENDER_PRESET_SELECTION=%1").arg(settings.fgPreset);
        }

        // Dynamic MFG parameters mean nothing in any other mode; they stay in
        // the settings (like an SR preset with the override off) but are not written.
        if (settings.fgMode.compare("DYNAMIC", Qt::CaseInsensitive) == 0) {
            if (settings.fgDynamicTargetFps > 0) {
                drsSettings << QString("NGX_DLSSG_DYNAMIC_TARGET_FRAME_RATE=%1").arg(settings.fgDynamicTargetFps);
            }
            if (settings.fgDynamicMaxCount > 0) {
                drsSettings << QString("NGX_DLSSG_DYNAMIC_MULTI_FRAME_COUNT_MAX=%1").arg(settings.fgDynamicMaxCount);
            }
        }
    }

    // Most recent games reach DLSS through Streamline, which ignores driver
    // overrides unless this is on — NVIDIA's R620 gaming guide: it "extends
    // the driver overrides to games using Streamline". DXVK-NVAPI knows the
    // name from 6eccf856 (2026-09-08; GE-Proton ≥ 11-7, Proton-CachyOS ≥
    // 11.0-20261005, Proton ≥ 11.0-3); an older one skips the unknown key and
    // applies the rest, so it needs no gate.
    if (settings.srOverride || settings.rrOverride || settings.fgOverride) {
        drsSettings << "SL_DLSS_OVERRIDE=on";
    }

    // Foreign entries, e.g. the DLSS 5 Neural Rendering keys (NGX_DLSS_NR_*).
    if (!settings.drsSettingsExtra.isEmpty()) {
        drsSettings << settings.drsSettingsExtra;
    }

    return drsSettings.join(",");
}

QString EnvBuilder::buildLaunchOptions(const DLSSSettings& settings)
{
    // Custom launch parameters, see splitCustom(). Their env vars join ours in
    // front of every command token, mangohud included.
    CustomParts custom = splitCustom(settings.customLaunchParams);

    QStringList envVars;
    for (const auto& kv : managedEnv(settings, custom.env)) {
        envVars << kv.first + '=' + shellValue(kv.second);
    }
    envVars << custom.env;

    // Everything from here on is the command part, which has to follow every
    // KEY=VALUE token: `mangohud FOO=1 game` would hand FOO=1 to mangohud as an
    // argument instead of setting it in the environment.
    QStringList tail;

    // Overlay. MANGOHUD=1 alone only switches on the Vulkan implicit layer;
    // OpenGL games need libMangoHud preloaded, and the mangohud wrapper script
    // is what arranges that.
    if (settings.enableMangoHud) {
        tail << "mangohud";
    }

    tail << custom.wrapper << QStringLiteral("%command%") << custom.args;

    return (envVars + tail).join(" ");
}

QProcessEnvironment EnvBuilder::buildEnvironment(const DLSSSettings& settings)
{
    // Not systemEnvironment(): inside an AppImage ours points at the bundle, and
    // a game that inherits that loads the bundle's libstdc++ over its own — from
    // a mount that disappears when we exit. Identity function everywhere else.
    QProcessEnvironment env = HostEnvironment::forChildProcess();

    QStringList customEnv = splitCustom(settings.customLaunchParams).env;
    for (const auto& kv : managedEnv(settings, customEnv)) {
        env.insert(kv.first, kv.second);
    }

    // Custom launch parameters: their KEY=VALUE portion goes into the process
    // environment. Wrapper and game arguments are customWrapper() and
    // customGameArgs().
    for (const QString& token : customEnv) {
        const int eq = token.indexOf('=');
        env.insert(token.left(eq), stripQuotes(token.mid(eq + 1)));
    }

    return env;
}

bool EnvBuilder::sameLaunchOptions(const QString& a, const QString& b)
{
    const auto normalised = [](const QString& s) {
        const QString t = s.simplified();
        return t.isEmpty() ? QStringLiteral("%command%") : t;
    };
    return normalised(a) == normalised(b);
}

EnvBuilder::ParsedLaunchOptions EnvBuilder::parseLaunchOptions(const QString& raw, const DLSSSettings& base)
{
    ParsedLaunchOptions result;
    result.settings = base;

    // Empty launch options: nothing to import, keep the base settings as-is.
    if (raw.trimmed().isEmpty()) {
        result.customParams = base.customLaunchParams;
        return result;
    }

    // Reset every field that buildLaunchOptions can emit so the import faithfully
    // reflects the Steam string (an absent token means the option is off). Fields
    // that are never written to launch options are left untouched from `base`.
    DLSSSettings& s = result.settings;
    for (const VarSpec& spec : varSpecs()) {
        if (spec.flag) s.*spec.flag = false;
    }
    s.enableNVAPI = true;   // on unless the string turns it off
    s.enablePrimeRenderOffload = false;
    s.enableVkd3dDescriptorHeap = false; s.disableVkd3dDescriptorHeap = false;
    s.vkd3dConfigExtra.clear();
    s.dlssUpgrade = false; s.dlssVersion.clear();
    s.srOverride = false; s.srMode.clear(); s.srPreset.clear(); s.srScalingRatio = 0;
    s.rrOverride = false; s.rrMode.clear(); s.rrPreset.clear(); s.rrScalingRatio = 0;
    s.fgOverride = false; s.fgMultiFrameCount = 0; s.fgMode.clear(); s.fgPreset.clear();
    s.fgDynamicTargetFps = 0; s.fgDynamicMaxCount = 0;
    s.drsSettingsExtra.clear();
    s.smoothMotionGraphicsQueue = false;
    s.enableFrameRateLimit = false; s.targetFrameRate = 60; s.dxvkConfigExtra.clear();
    s.enableProtonHDR = false;
    s.protonUseD7VK = false;
    s.protonNoSteamInput = false; s.protonPreferSdl = false;
    s.enableMangoHud = false;

    const QStringList tokens = tokenize(raw);

    // PRIME render offload is emitted as a trio; its two companion variables
    // are only consumed when the main flag is present, so a lone companion
    // set for other reasons survives as a custom param.
    bool primeActive = false;
    for (const QString& token : tokens) {
        if (token == "%command%") break;
        if (token.startsWith("__NV_PRIME_RENDER_OFFLOAD=")) {
            primeActive = (stripQuotes(token.section('=', 1)) != "0");
            break;
        }
    }

    QStringList leftover;
    bool seenCommand = false;
    for (const QString& token : tokens) {
        if (token == "%command%") {
            seenCommand = true;
            leftover << token;
            continue;
        }
        if (seenCommand) {
            // Everything after %command% is a game argument — preserve verbatim.
            leftover << token;
            continue;
        }
        // The MangoHud wrapper, as buildLaunchOptions writes it. Consumed rather
        // than kept as a custom param, or the next rebuild would emit it twice.
        // Any other wrapper (gamemoderun, …) falls through to `leftover` and is
        // re-applied from there — see customWrapper().
        if (token == "mangohud") {
            s.enableMangoHud = true;
            continue;
        }
        int eq = token.indexOf('=');
        if (eq > 0) {
            const QString key = token.left(eq);
            if (applyKnownEnvVar(s, key, stripQuotes(token.mid(eq + 1)))) {
                continue;
            }
            if (primeActive && (key == "__GLX_VENDOR_LIBRARY_NAME" ||
                                key == "__VK_LAYER_NV_optimus")) {
                continue;  // part of the PRIME trio, re-emitted on rebuild
            }
        }
        // Unrecognised pre-command token (custom env var or flag).
        leftover << token;
    }

    result.customParams = leftover.join(" ");

    // Without %command% Steam appends the string to the game's command line.
    // Spelled out, "-novid -console" becomes "%command% -novid -console" — which
    // is what it meant all along, and what the custom-params field then shows.
    if (!seenCommand) {
        const CustomParts parts = splitCustom(result.customParams);
        if (!parts.args.isEmpty()) {
            result.customParams =
                (parts.env + QStringList{QStringLiteral("%command%")} + parts.args).join(" ");
        }
    }
    s.adoptCustomScaling();
    return result;
}

QStringList EnvBuilder::customGameArgs(const DLSSSettings& settings)
{
    return splitCustom(settings.customLaunchParams).args;
}

QStringList EnvBuilder::customWrapper(const DLSSSettings& settings)
{
    return splitCustom(settings.customLaunchParams).wrapper;
}
