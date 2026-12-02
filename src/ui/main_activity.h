#pragma once
#ifdef __SWITCH__
#include <borealis.hpp>
#include "../app/stream_controller.h"
#include "stream_settings_activity.h"
#include <memory>
#include <atomic>
#include <cstdint>
#include <string>

namespace lunar::ui {

class MainActivity : public brls::Activity {
public:
    MainActivity(std::shared_ptr<app::StreamController> ctrl);
    ~MainActivity();
    brls::View* createContentView() override;
    void onResume() override;

private:
    std::shared_ptr<app::StreamController> ctrl_;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
    std::shared_ptr<std::atomic<bool>> connecting_ = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<bool>> fetching_consoles_ = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<bool>> fetching_cloud_ = std::make_shared<std::atomic<bool>>(false);
    brls::Label* gamer_tag_ = nullptr;
    brls::Label* plan_label_ = nullptr;
    brls::ScrollingFrame* content_scroll_ = nullptr;
    brls::Box* console_list_ = nullptr;
    brls::Label* status_ = nullptr;
    brls::Button* source_my_xbox_ = nullptr;
    brls::Button* source_cloud_ = nullptr;
    brls::Button* refresh_btn_ = nullptr;
    brls::Button* cloud_search_btn_ = nullptr;
    brls::Label* content_title_ = nullptr;
    brls::Label* content_subtitle_ = nullptr;
    enum class HomeSection { MyXbox, Cloud };
    HomeSection section_ = HomeSection::MyXbox;
    std::string cloud_search_query_;
    size_t cloud_visible_limit_ = 16;
    uint32_t cloud_poster_batch_ = 0;

    int stream_width_ = 1280;
    int stream_height_ = 720;
    int stream_bitrate_kbps_ = 10000;
    std::string preferred_xbox_ip_;
    std::string preferred_game_language_ = "auto";
    stream::VideoBackend video_backend_ = stream::VideoBackend::HardwareZeroCopy;
    stream::PostProcessMode post_process_mode_ = stream::PostProcessMode::Off;
    bool dithering_enabled_ = false;
    bool vibration_enabled_ = true;
    int rumble_strength_percent_ = 50;
    std::atomic<bool> signout_running_{false};

    void startConsoleStream(const std::string& server_id, const std::string& console_name);
    void startCloudTitleStream(const std::string& title_id, const std::string& title_name);
    void installStateCallback();
    void refreshConsoles();
    void refreshCloudTitles();
    void rebuildCloudList(size_t preserved_card_index = static_cast<size_t>(-1));
    void setHomeSection(HomeSection section);
    void highlightHomeSection();
    void updateSectionChrome();
    void promptCloudSearch();
    const char* sectionEyebrowKey() const;
    void prepareConsoleListForReplacement(brls::View* preferred_focus = nullptr);
    void setConsoleListMessage(const std::string& message);
    void setListLoading(const std::string& title, const std::string& detail);
    void setFetchControlsEnabled(bool enabled);
    void confirmSignOut();
    void resetToAuthActivity();
    void refreshCurrentSource();
    void openStreamSettings();
    void applyStreamSettings(const StreamSettingsSnapshot& settings);
};

} // namespace lunar::ui
#endif
