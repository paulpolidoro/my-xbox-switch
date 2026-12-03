#ifdef __SWITCH__
#include "stream_settings_activity.h"

#include "i18n.h"
#include "ui_style.h"
#include "../common.h"
#include "../common/atomic_file.h"
#include "../diagnostics.h"

#include <cJSON.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace lunar::ui {
namespace {

struct ResolutionOption {
    int width;
    int height;
    const char* label_key;
};

const ResolutionOption kResolutions[] = {
    {1280, 720, "lunarnx/settings/resolution_720p"},
    {1920, 1080, "lunarnx/settings/resolution_1080p"},
    {2560, 1440, "lunarnx/settings/resolution_1440p"},
};

constexpr int kBitrateKbps[] = {5000, 10000, 15000, 20000, 30000};
constexpr const char* kBitrateLabelKeys[] = {
    "lunarnx/settings/bitrate_5",
    "lunarnx/settings/bitrate_10",
    "lunarnx/settings/bitrate_15",
    "lunarnx/settings/bitrate_20",
    "lunarnx/settings/bitrate_30",
};

struct LanguageOption {
    const char* value;
    const char* label_key;
};

const LanguageOption kLanguages[] = {
    {"auto", "lunarnx/settings/language_auto"},
    {"pt-BR", "lunarnx/settings/language_portuguese"},
    {"en-US", "lunarnx/settings/language_english"},
    {"zh-Hans", "lunarnx/settings/language_simplified"},
    {"zh-Hant", "lunarnx/settings/language_traditional"},
};

int languageIndex(const std::string& language) {
    for (int i = 0; i < 5; ++i) {
        if (language == kLanguages[i].value) return i;
    }
    return 1;
}

int resolutionIndex(int height) {
    if (height >= 1440) return 2;
    if (height >= 1080) return 1;
    return 0;
}

int bitrateIndex(int bitrate_kbps) {
    int closest = 0;
    for (int i = 1; i < 5; ++i) {
        if (std::abs(kBitrateKbps[i] - bitrate_kbps) <
            std::abs(kBitrateKbps[closest] - bitrate_kbps)) {
            closest = i;
        }
    }
    return closest;
}

std::string trimCopy(std::string value) {
    while (!value.empty() &&
           std::isspace(static_cast<unsigned char>(value.front()))) {
        value.erase(value.begin());
    }
    while (!value.empty() &&
           std::isspace(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }
    return value;
}

bool isIpv4Address(const std::string& ip) {
    int parts = 0;
    size_t index = 0;
    while (parts < 4) {
        if (index >= ip.size() ||
            !std::isdigit(static_cast<unsigned char>(ip[index]))) {
            return false;
        }
        int value = 0;
        int digits = 0;
        while (index < ip.size() &&
               std::isdigit(static_cast<unsigned char>(ip[index]))) {
            value = value * 10 + (ip[index] - '0');
            ++digits;
            ++index;
            if (digits > 3 || value > 255) return false;
        }
        if (digits == 0) return false;
        ++parts;
        if (parts < 4) {
            if (index >= ip.size() || ip[index] != '.') return false;
            ++index;
        }
    }
    return index == ip.size();
}

std::string systemGameLanguage() {
    uint64_t language_code = 0;
    if (R_FAILED(setGetSystemLanguage(&language_code))) return "en-US";
    char name[sizeof(language_code) + 1] = {};
    std::memcpy(name, &language_code, sizeof(language_code));
    const std::string language(name);

    if (language == "ja") return "ja-JP";
    if (language == "en-US" || language == "en-GB") return language;
    if (language == "fr" || language == "fr-CA") return "fr-FR";
    if (language == "de") return "de-DE";
    if (language == "it") return "it-IT";
    if (language == "es") return "es-ES";
    if (language == "es-419") return "es-MX";
    if (language == "zh-CN" || language == "zh-Hans") return "zh-CN";
    if (language == "zh-TW" || language == "zh-Hant") return "zh-TW";
    if (language == "ko") return "ko-KR";
    if (language == "nl") return "nl-NL";
    if (language == "pt" || language == "pt-PT") return "pt-PT";
    if (language == "pt-BR") return "pt-BR";
    if (language == "ru") return "ru-RU";
    return "en-US";
}

cJSON* readConfig() {
    const char* path = lunar::get_config_path();
    cJSON* root = nullptr;
    FILE* input = std::fopen(path, "rb");
    if (!input) input = std::fopen((std::string(path) + ".bak").c_str(), "rb");
    if (input) {
        if (std::fseek(input, 0, SEEK_END) == 0) {
            long len = std::ftell(input);
            if (len > 0) {
                std::rewind(input);
                std::string data(static_cast<size_t>(len), '\0');
                if (std::fread(data.data(), 1, static_cast<size_t>(len), input) ==
                    static_cast<size_t>(len)) {
                    root = cJSON_Parse(data.c_str());
                }
            }
        }
        std::fclose(input);
    }
    if (!root) root = cJSON_CreateObject();
    return root;
}

bool writeConfig(cJSON* root) {
    if (!root) return false;
    char* json = cJSON_Print(root);
    if (!json) return false;
    const bool written = lunar::writeFileAtomically(lunar::get_config_path(), json);
    std::free(json);
    return written;
}

constexpr int kRumbleStrengths[] = {25, 50, 75, 100};

int rumbleStrengthIndex(int percent) {
    int closest = 0;
    for (int i = 1; i < 4; ++i) {
        if (std::abs(kRumbleStrengths[i] - percent) <
            std::abs(kRumbleStrengths[closest] - percent)) {
            closest = i;
        }
    }
    return closest;
}

const char* videoBackendConfigValue(stream::VideoBackend backend) {
    switch (backend) {
        case stream::VideoBackend::HardwareCopyOut: return "hardware_copy_out";
        case stream::VideoBackend::Software: return "software";
        case stream::VideoBackend::HardwareZeroCopy:
        default: return "hardware_zero_copy";
    }
}

stream::VideoBackend parseVideoBackend(const char* value) {
    if (value && std::strcmp(value, "hardware_copy_out") == 0) {
        return stream::VideoBackend::HardwareCopyOut;
    }
    if (value && std::strcmp(value, "software") == 0) {
        return stream::VideoBackend::Software;
    }
    if (value && std::strcmp(value, "hardware") == 0) {
        return stream::VideoBackend::HardwareCopyOut;
    }
    return stream::VideoBackend::HardwareZeroCopy;
}

const char* postProcessConfigValue(stream::PostProcessMode mode) {
    switch (mode) {
        case stream::PostProcessMode::Upscale: return "upscale";
        case stream::PostProcessMode::UpscaleRcas: return "upscale_rcas";
        case stream::PostProcessMode::Off:
        default: return "off";
    }
}

stream::PostProcessMode parsePostProcess(const char* value) {
    if (value && std::strcmp(value, "upscale") == 0) {
        return stream::PostProcessMode::Upscale;
    }
    if (value && std::strcmp(value, "upscale_rcas") == 0) {
        return stream::PostProcessMode::UpscaleRcas;
    }
    return stream::PostProcessMode::Off;
}

} // namespace

std::string resolvePreferredGameLanguage(const std::string& configured_locale) {
    return configured_locale.empty() || configured_locale == "auto"
        ? systemGameLanguage() : configured_locale;
}

StreamSettingsSnapshot loadStreamSettings() {
    StreamSettingsSnapshot settings;
    cJSON* root = readConfig();
    if (!root) return settings;

    const cJSON* resolution = cJSON_GetObjectItemCaseSensitive(root, "resolution");
    if (cJSON_IsNumber(resolution)) {
        const int index = resolutionIndex(resolution->valueint);
        settings.width = kResolutions[index].width;
        settings.height = kResolutions[index].height;
    }
    const cJSON* bitrate = cJSON_GetObjectItemCaseSensitive(root, "bitrate");
    if (cJSON_IsNumber(bitrate) && bitrate->valuedouble > 0) {
        settings.bitrate_kbps = kBitrateKbps[bitrateIndex(
            static_cast<int>(bitrate->valuedouble * 1000.0))];
    }
    const cJSON* xbox_ip = cJSON_GetObjectItemCaseSensitive(root, "preferred_xbox_ip");
    if (cJSON_IsString(xbox_ip) && xbox_ip->valuestring &&
        isIpv4Address(xbox_ip->valuestring)) {
        settings.preferred_xbox_ip = xbox_ip->valuestring;
    }
    const cJSON* swap_face = cJSON_GetObjectItemCaseSensitive(root, "swap_face_buttons");
    if (cJSON_IsBool(swap_face)) settings.swap_face_buttons = cJSON_IsTrue(swap_face);
    const cJSON* game_language =
        cJSON_GetObjectItemCaseSensitive(root, "preferred_game_language");
    if (cJSON_IsString(game_language) && game_language->valuestring &&
        game_language->valuestring[0]) {
        settings.preferred_game_language = game_language->valuestring;
    }
    const cJSON* backend = cJSON_GetObjectItemCaseSensitive(root, "video_backend");
    settings.video_backend = parseVideoBackend(
        cJSON_IsString(backend) ? backend->valuestring : nullptr);
    const cJSON* post = cJSON_GetObjectItemCaseSensitive(root, "post_process_mode");
    settings.post_process_mode = parsePostProcess(
        cJSON_IsString(post) ? post->valuestring : nullptr);
    const cJSON* dithering = cJSON_GetObjectItemCaseSensitive(root, "dithering");
    if (cJSON_IsBool(dithering)) settings.dithering_enabled = cJSON_IsTrue(dithering);
    const cJSON* vibration = cJSON_GetObjectItemCaseSensitive(root, "vibration");
    if (cJSON_IsBool(vibration)) settings.vibration_enabled = cJSON_IsTrue(vibration);
    const cJSON* strength =
        cJSON_GetObjectItemCaseSensitive(root, "rumble_strength_percent");
    if (cJSON_IsNumber(strength)) {
        settings.rumble_strength_percent = std::clamp(strength->valueint, 0, 100);
    }
    const cJSON* show_quality =
        cJSON_GetObjectItemCaseSensitive(root, "show_connection_quality");
    if (cJSON_IsBool(show_quality)) {
        settings.show_connection_quality = cJSON_IsTrue(show_quality);
    }
    const cJSON* show_fps =
        cJSON_GetObjectItemCaseSensitive(root, "show_stream_fps");
    if (cJSON_IsBool(show_fps)) settings.show_stream_fps = cJSON_IsTrue(show_fps);
    const cJSON* connection_debug =
        cJSON_GetObjectItemCaseSensitive(root, "connection_debug");
    if (cJSON_IsBool(connection_debug)) {
        settings.connection_debug = cJSON_IsTrue(connection_debug);
    }
    cJSON_Delete(root);
    return settings;
}

bool saveStreamSettings(const StreamSettingsSnapshot& settings) {
    cJSON* root = readConfig();
    if (!root) return false;
    cJSON_DeleteItemFromObject(root, "resolution");
    cJSON_AddNumberToObject(root, "resolution", settings.height);
    cJSON_DeleteItemFromObject(root, "bitrate");
    cJSON_AddNumberToObject(root, "bitrate", settings.bitrate_kbps / 1000.0);
    cJSON_DeleteItemFromObject(root, "preferred_xbox_ip");
    cJSON_AddStringToObject(root, "preferred_xbox_ip",
                            settings.preferred_xbox_ip.c_str());
    cJSON_DeleteItemFromObject(root, "swap_face_buttons");
    cJSON_AddBoolToObject(root, "swap_face_buttons", settings.swap_face_buttons);
    cJSON_DeleteItemFromObject(root, "preferred_game_language");
    cJSON_AddStringToObject(root, "preferred_game_language",
                            settings.preferred_game_language.c_str());
    cJSON_DeleteItemFromObject(root, "video_backend");
    cJSON_AddStringToObject(root, "video_backend",
                            videoBackendConfigValue(settings.video_backend));
    cJSON_DeleteItemFromObject(root, "post_process_mode");
    cJSON_AddStringToObject(root, "post_process_mode",
                            postProcessConfigValue(settings.post_process_mode));
    cJSON_DeleteItemFromObject(root, "dithering");
    cJSON_AddBoolToObject(root, "dithering", settings.dithering_enabled);
    cJSON_DeleteItemFromObject(root, "vibration");
    cJSON_AddBoolToObject(root, "vibration", settings.vibration_enabled);
    cJSON_DeleteItemFromObject(root, "rumble_strength_percent");
    cJSON_AddNumberToObject(root, "rumble_strength_percent",
                            settings.rumble_strength_percent);
    cJSON_DeleteItemFromObject(root, "show_connection_quality");
    cJSON_AddBoolToObject(root, "show_connection_quality",
                          settings.show_connection_quality);
    cJSON_DeleteItemFromObject(root, "show_stream_fps");
    cJSON_AddBoolToObject(root, "show_stream_fps", settings.show_stream_fps);
    cJSON_DeleteItemFromObject(root, "connection_debug");
    cJSON_AddBoolToObject(root, "connection_debug", settings.connection_debug);
    const bool written = writeConfig(root);
    cJSON_Delete(root);
    return written;
}

StreamSettingsActivity::StreamSettingsActivity(
    std::shared_ptr<app::StreamController> ctrl,
    StreamSettingsSnapshot settings,
    CompletionCallback completion,
    StreamSettingsScope scope)
    : ctrl_(std::move(ctrl)),
      settings_(settings),
      completion_(std::move(completion)),
      scope_(scope) {}

brls::View* StreamSettingsActivity::createContentView() {
    const auto& p = uiPalette();
    auto* scroll = new brls::ScrollingFrame();
    scroll->setBackgroundColor(p.background);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
    scroll->registerAction(brls::getStr("lunarnx/settings/back_action"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            closeSettings();
            return true;
        });

    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(18, 52, 32, 52);
    root->setBackgroundColor(p.background);
    scroll->setContentView(root);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/settings/app_section"),
        brls::getStr("lunarnx/settings/app_section_detail")));
    auto* app_card = makeUiCard();
    app_card->setPadding(4, 8, 4, 8);
    std::vector<std::string> language_labels;
    language_labels.reserve(5);
    for (const auto& option : kLanguages) {
        language_labels.emplace_back(brls::getStr(option.label_key));
    }
    auto* language = new brls::SelectorCell();
    language->init(brls::getStr("lunarnx/settings/language"),
        language_labels,
        languageIndex(getConfiguredLanguage()),
        [](int selected) {
            selected = std::max(0, std::min(selected, 4));
            if (!saveConfiguredLanguage(kLanguages[selected].value)) {
                brls::Application::notify(
                    brls::getStr("lunarnx/settings/language_save_failed"));
                return;
            }
            brls::Application::notify(
                getLanguageRestartNotice(kLanguages[selected].value));
        });
    app_card->addView(language);
    auto* connection_debug = new brls::BooleanCell();
    connection_debug->init(brls::getStr("lunarnx/settings/connection_debug"),
        settings_.connection_debug,
        [this](bool enabled) {
            settings_.connection_debug = enabled;
        });
    app_card->addView(connection_debug);
    root->addView(app_card);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/settings/video_section"),
        brls::getStr("lunarnx/settings/video_section_detail")));
    auto* video_card = makeUiCard();
    video_card->setPadding(4, 8, 4, 8);

    std::vector<std::string> resolution_labels;
    resolution_labels.reserve(3);
    for (const auto& option : kResolutions) {
        resolution_labels.emplace_back(brls::getStr(option.label_key));
    }
    auto* resolution = new brls::SelectorCell();
    resolution->init(brls::getStr("lunarnx/settings/resolution"),
        resolution_labels,
        resolutionIndex(settings_.height),
        [this](int selected) {
            selected = std::max(0, std::min(selected, 2));
            settings_.width = kResolutions[selected].width;
            settings_.height = kResolutions[selected].height;
        });
    video_card->addView(resolution);

    std::vector<std::string> bitrate_labels;
    bitrate_labels.reserve(5);
    for (const char* key : kBitrateLabelKeys) {
        bitrate_labels.emplace_back(brls::getStr(key));
    }
    auto* bitrate = new brls::SelectorCell();
    bitrate->init(brls::getStr("lunarnx/settings/bitrate"),
        bitrate_labels,
        bitrateIndex(settings_.bitrate_kbps),
        [this](int selected) {
            selected = std::max(0, std::min(selected, 4));
            settings_.bitrate_kbps = kBitrateKbps[selected];
        });
    video_card->addView(bitrate);

    int backend_index = 0;
    if (settings_.video_backend == stream::VideoBackend::HardwareCopyOut) {
        backend_index = 1;
    } else if (settings_.video_backend == stream::VideoBackend::Software) {
        backend_index = 2;
    }
    auto* decoder = new brls::SelectorCell();
    decoder->init(brls::getStr("lunarnx/settings/decoder"),
        {brls::getStr("lunarnx/settings/decoder_hardware"),
         brls::getStr("lunarnx/settings/decoder_copy"),
         brls::getStr("lunarnx/settings/decoder_software")},
        backend_index,
        [this](int selected) {
            if (selected == 1) {
                settings_.video_backend = stream::VideoBackend::HardwareCopyOut;
            } else if (selected == 2) {
                settings_.video_backend = stream::VideoBackend::Software;
            } else {
                settings_.video_backend = stream::VideoBackend::HardwareZeroCopy;
            }
            if (ctrl_) ctrl_->setDefaultVideoBackend(settings_.video_backend);
        });
    video_card->addView(decoder);
    root->addView(video_card);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/settings/overlay_section"),
        brls::getStr("lunarnx/settings/overlay_section_detail")));
    auto* overlay_card = makeUiCard();
    overlay_card->setPadding(4, 8, 4, 8);
    auto* show_quality = new brls::BooleanCell();
    show_quality->init(brls::getStr("lunarnx/settings/show_connection_quality"),
        settings_.show_connection_quality,
        [this](bool enabled) {
            settings_.show_connection_quality = enabled;
        });
    overlay_card->addView(show_quality);
    auto* show_fps = new brls::BooleanCell();
    show_fps->init(brls::getStr("lunarnx/settings/show_stream_fps"),
        settings_.show_stream_fps,
        [this](bool enabled) {
            settings_.show_stream_fps = enabled;
        });
    overlay_card->addView(show_fps);
    root->addView(overlay_card);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/settings/controller_section"),
        brls::getStr("lunarnx/settings/swap_face_buttons_detail")));
    auto* controller_card = makeUiCard();
    controller_card->setPadding(4, 8, 4, 8);
    auto* vibration = new brls::BooleanCell();
    vibration->init(brls::getStr("lunarnx/settings/vibration"),
        settings_.vibration_enabled,
        [this](bool enabled) {
            settings_.vibration_enabled = enabled;
            if (ctrl_) ctrl_->setRumbleEnabled(enabled);
        });
    controller_card->addView(vibration);

    auto* rumble_strength = new brls::SelectorCell();
    rumble_strength->init(brls::getStr("lunarnx/settings/rumble_strength"),
        {"25%", "50%", "75%", "100%"},
        rumbleStrengthIndex(settings_.rumble_strength_percent),
        [this](int selected) {
            selected = std::max(0, std::min(selected, 3));
            settings_.rumble_strength_percent = kRumbleStrengths[selected];
            if (ctrl_) {
                ctrl_->setRumbleStrengthPercent(settings_.rumble_strength_percent);
            }
        });
    controller_card->addView(rumble_strength);

    auto* swap_faces = new brls::BooleanCell();
    swap_faces->init(brls::getStr("lunarnx/settings/swap_face_buttons"),
        settings_.swap_face_buttons,
        [this](bool enabled) {
            settings_.swap_face_buttons = enabled;
        });
    controller_card->addView(swap_faces);
    root->addView(controller_card);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/settings/xbox_ip"),
        brls::getStr("lunarnx/settings/xbox_ip_hint")));
    auto* network_card = makeUiCard();
    network_card->setPadding(4, 8, 4, 8);
    auto* xbox_ip = new brls::DetailCell();
    xbox_ip->setText(brls::getStr("lunarnx/settings/xbox_ip"));
    xbox_ip->setDetailText(settings_.preferred_xbox_ip.empty()
        ? brls::getStr("lunarnx/settings/xbox_ip_auto")
        : settings_.preferred_xbox_ip);
    xbox_ip->registerClickAction([this, xbox_ip](brls::View*) -> bool {
        brls::Application::getImeManager()->openForText(
            [this, xbox_ip](const std::string& text) {
                const std::string ip = trimCopy(text);
                if (!ip.empty() && !isIpv4Address(ip)) {
                    brls::Application::notify(
                        brls::getStr("lunarnx/settings/xbox_ip_invalid"));
                    return;
                }
                settings_.preferred_xbox_ip = ip;
                xbox_ip->setDetailText(ip.empty()
                    ? brls::getStr("lunarnx/settings/xbox_ip_auto")
                    : ip);
            },
            brls::getStr("lunarnx/settings/xbox_ip"),
            brls::getStr("lunarnx/settings/xbox_ip_hint"),
            15,
            settings_.preferred_xbox_ip,
            0);
        return true;
    });
    network_card->addView(xbox_ip);
    root->addView(network_card);

    auto* close = new brls::Button();
    close->setText(brls::getStr("lunarnx/common/done"));
    stylePrimaryButton(close);
    close->setMarginTop(28);
    close->registerClickAction([this](brls::View*) -> bool {
        closeSettings();
        return true;
    });
    root->addView(close);

    auto* hint = makeMutedLabel(brls::getStr("lunarnx/settings/footer_back"), 13);
    hint->setHeight(34);
    hint->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
    root->addView(hint);
    return makeAppFrame(brls::getStr("lunarnx/common/settings"), scroll);
}

void StreamSettingsActivity::closeSettings() {
    if (closed_) return;
    closed_ = true;
    saveStreamSettings(settings_);
    if (completion_) completion_(settings_);
    brls::Application::popActivity(brls::TransitionAnimation::NONE);
}

} // namespace lunar::ui
#endif
