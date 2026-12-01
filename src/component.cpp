#define NOMINMAX
#include <windows.h>
#include <roapi.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>

#include <foobar2000/SDK/foobar2000.h>

#include "timeline.h"

#include <atomic>
#include <memory>

DECLARE_COMPONENT_VERSION(
    "Windows SMTC for foobar2000", "0.1.0",
    "Publishes foobar2000 track tags and playback progress to Windows SMTC.");
VALIDATE_COMPONENT_FILENAME("foo_windows_smtc.dll");

namespace {
using namespace winrt::Windows::Media;
using winrt::Windows::Foundation::TimeSpan;

class runtime_apartment {
public:
    runtime_apartment() {
        const HRESULT status = RoInitialize(RO_INIT_SINGLETHREADED);
        if (status != RPC_E_CHANGED_MODE) winrt::check_hresult(status);
        owns_initialization_ = SUCCEEDED(status);
    }

    ~runtime_apartment() {
        if (owns_initialization_) RoUninitialize();
    }

    runtime_apartment(const runtime_apartment&) = delete;
    runtime_apartment& operator=(const runtime_apartment&) = delete;

private:
    bool owns_initialization_ = false;
};

winrt::hstring utf8_tag(const file_info& info, const char* field) {
    const char* value = info.meta_get(field, 0);
    return value ? winrt::to_hstring(value) : winrt::hstring{};
}

class publisher final : public play_callback {
public:
    publisher() {
        const HWND window = core_api::get_main_window();
        auto factory = winrt::get_activation_factory<
            SystemMediaTransportControls, ISystemMediaTransportControlsInterop>();
        winrt::check_hresult(factory->GetForWindow(
            window, winrt::guid_of<SystemMediaTransportControls>(), winrt::put_abi(controls_)));
        controls_.IsEnabled(false);
        controls_.IsPlayEnabled(true);
        controls_.IsPauseEnabled(true);
        controls_.IsStopEnabled(true);
        controls_.IsNextEnabled(true);
        controls_.IsPreviousEnabled(true);
        refresh_active_track();
        register_controls();
        try {
            play_callback_manager::get()->register_callback(this, flag_on_playback_all, false);
        } catch (...) {
            release_controls();
            throw;
        }
    }

    ~publisher() {
        accepting_commands_->store(false);
        play_callback_manager::get()->unregister_callback(this);
        release_controls();
    }

    void on_playback_starting(play_control::t_track_command, bool paused) noexcept override {
        paused_ = paused;
    }

    void on_playback_new_track(metadb_handle_ptr track) noexcept override {
        active_track_ = track;
        position_ = 0;
        publish_track();
    }

    void on_playback_stop(play_control::t_stop_reason reason) noexcept override {
        if (reason == play_control::stop_reason_starting_another) return;
        active_track_.release();
        duration_ = position_ = 0;
        protect([&] {
            controls_.PlaybackStatus(MediaPlaybackStatus::Stopped);
            publish_timeline();
            auto updater = controls_.DisplayUpdater();
            updater.ClearAll();
            updater.Update();
            controls_.IsEnabled(false);
        });
    }

    void on_playback_seek(double seconds) noexcept override {
        update_position(seconds);
    }

    void on_playback_pause(bool paused) noexcept override {
        paused_ = paused;
        if (!active_track_.is_valid()) return;
        protect([&] {
            position_ = play_control::get()->playback_get_position();
            publish_timeline();
            publish_status();
        });
    }

    void on_playback_edited(metadb_handle_ptr track) noexcept override {
        if (active_track_ == track) publish_track();
    }

    void on_playback_dynamic_info(const file_info&) noexcept override {}
    void on_volume_change(float) noexcept override {}

    void on_playback_dynamic_info_track(const file_info& snapshot) noexcept override {
        if (active_track_.is_valid()) publish_track(&snapshot);
    }

    void on_playback_time(double seconds) noexcept override {
        update_position(seconds);
    }

private:
    runtime_apartment apartment_;
    SystemMediaTransportControls controls_{nullptr};
    winrt::event_token buttons_{};
    winrt::event_token seeks_{};
    std::shared_ptr<std::atomic_bool> accepting_commands_ = std::make_shared<std::atomic_bool>(true);
    metadb_handle_ptr active_track_;
    double duration_ = 0;
    double position_ = 0;
    bool paused_ = false;
    bool logged_failure_ = false;

    template<typename Operation>
    void protect(Operation operation) noexcept {
        try {
            operation();
            logged_failure_ = false;
        } catch (const winrt::hresult_error& error) {
            if (!logged_failure_) {
                console::printf("Windows SMTC: Windows rejected an update (0x%08X).",
                                static_cast<unsigned int>(error.code().value));
            }
            logged_failure_ = true;
        } catch (...) {
            if (!logged_failure_) console::error("Windows SMTC: Could not update playback information.");
            logged_failure_ = true;
        }
    }

    void refresh_active_track() {
        auto player = play_control::get();
        if (player->get_now_playing(active_track_) && active_track_.is_valid()) {
            paused_ = player->is_paused();
            position_ = player->playback_get_position();
            publish_track();
        }
    }

    void publish_track(const file_info* dynamic = nullptr) noexcept {
        protect([&] {
            file_info_impl stored;
            active_track_->get_info(stored);
            const auto tag = [&](const char* name) {
                const auto value = dynamic ? utf8_tag(*dynamic, name) : winrt::hstring{};
                return value.empty() ? utf8_tag(stored, name) : value;
            };
            auto title = tag("title");
            if (title.empty()) {
                pfc::string8 filename;
                active_track_->format_title_legacy(nullptr, filename, "$filename(%path%)", nullptr);
                title = winrt::to_hstring(filename.c_str());
            }

            duration_ = active_track_->get_length();
            auto updater = controls_.DisplayUpdater();
            updater.Type(MediaPlaybackType::Music);
            auto music = updater.MusicProperties();
            music.Title(title);
            music.Artist(tag("artist"));
            music.AlbumTitle(tag("album"));
            music.AlbumArtist(tag("album artist"));
            updater.Update();
            controls_.IsEnabled(true);
            publish_status();
            publish_timeline();
        });
    }

    void update_position(double seconds) noexcept {
        if (!active_track_.is_valid()) return;
        position_ = seconds;
        protect([&] { publish_timeline(); });
    }

    void publish_status() {
        controls_.PlaybackStatus(paused_ ? MediaPlaybackStatus::Paused : MediaPlaybackStatus::Playing);
    }

    void publish_timeline() {
        const auto time = windows_smtc::make_timeline(duration_, position_);
        SystemMediaTransportControlsTimelineProperties props;
        props.StartTime(TimeSpan{0});
        props.EndTime(TimeSpan{time.duration});
        props.MinSeekTime(TimeSpan{0});
        props.MaxSeekTime(TimeSpan{time.duration});
        props.Position(TimeSpan{time.position});
        controls_.UpdateTimelineProperties(props);
    }

    void register_controls() {
        const auto accepting = accepting_commands_;
        buttons_ = controls_.ButtonPressed([accepting](auto const&, auto const& args) {
            try {
                const auto button = args.Button();
                fb2k::inMainThread([accepting, button] {
                    if (!accepting->load()) return;
                    try {
                        auto player = play_control::get();
                        switch (button) {
                        case SystemMediaTransportControlsButton::Play:
                            if (player->is_paused()) player->pause(false);
                            else if (!player->is_playing()) player->start();
                            break;
                        case SystemMediaTransportControlsButton::Pause:
                            if (player->is_playing()) player->pause(true);
                            break;
                        case SystemMediaTransportControlsButton::Stop:
                            player->stop();
                            break;
                        case SystemMediaTransportControlsButton::Next:
                            player->start(play_control::track_command_next);
                            break;
                        case SystemMediaTransportControlsButton::Previous:
                            player->start(play_control::track_command_prev);
                            break;
                        default:
                            break;
                        }
                    } catch (...) {
                        console::error("Windows SMTC: Could not apply a media button.");
                    }
                });
            } catch (...) {
                console::error("Windows SMTC: Could not queue a media button.");
            }
        });
        try {
            seeks_ = controls_.PlaybackPositionChangeRequested([accepting](auto const&, auto const& args) {
                try {
                    const double seconds = static_cast<double>(args.RequestedPlaybackPosition().count())
                        / windows_smtc::ticks_per_second;
                    fb2k::inMainThread([accepting, seconds] {
                        if (!accepting->load() || !std::isfinite(seconds) || seconds < 0) return;
                        try {
                            auto player = play_control::get();
                            if (player->playback_can_seek()) player->playback_seek(seconds);
                        } catch (...) {
                            console::error("Windows SMTC: Could not apply a seek.");
                        }
                    });
                } catch (...) {
                    console::error("Windows SMTC: Could not queue a seek.");
                }
            });
        } catch (...) {
            controls_.ButtonPressed(buttons_);
            throw;
        }
    }

    void release_controls() noexcept {
        protect([&] {
            controls_.ButtonPressed(buttons_);
            controls_.PlaybackPositionChangeRequested(seeks_);
            controls_.IsEnabled(false);
        });
    }
};

class lifecycle : public initquit {
public:
    void on_init() override {
        try {
            publisher_ = std::make_unique<publisher>();
        } catch (const winrt::hresult_error& error) {
            console::printf("Windows SMTC: Initialization failed (0x%08X).",
                            static_cast<unsigned int>(error.code().value));
        } catch (...) {
            console::error("Windows SMTC: Initialization failed.");
        }
    }

    void on_quit() override {
        publisher_.reset();
    }

private:
    std::unique_ptr<publisher> publisher_;
};

initquit_factory_t<lifecycle> lifecycle_factory;
}
