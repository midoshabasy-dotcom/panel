#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "assets/lang_config.h"
#include "panel_tools.h"
#include "panel_web.h"
#include "panel_msg.h"

class PanelCodec : public NoAudioCodecSimplex {
public:
    using NoAudioCodecSimplex::NoAudioCodecSimplex;
protected:
    int Read(int16_t* dest, int samples) override {
        int n = NoAudioCodecSimplex::Read(dest, samples);
        panel::ApplyGain(dest, n);
        panel::RecTap(dest, n);
        return n;
    }
};

class CompactWifiBoard : public WifiBoard {
private:
    Button boot_button_;

    static void PanelTask(void*) {
        int tick = 0;
        while (true) {
            vTaskDelay(pdMS_TO_TICKS(50));
            panel::PollSwitches();
            if (++tick % 20) continue;                 // الباقى مرة كل ثانية
            if (tick == 20 * 20) panel::StartClock();  // بعد 20 ثانية من التشغيل
            panel::TickTimers();
            panel::TickReminders();
            panel::TickRecord();
            if (panel::Now())
                panel::StartWeb(Application::GetInstance().GetDeviceState() != kDeviceStateWifiConfiguring);
            if (panel::ring_left > 0) {
                if (panel::ring_left % 6 == 0 && !panel::playing) {   // ما نقطعش النغمة وهى شغالة
                    struct stat st;
                    if (stat(panel::Path("/alarm/alarm.wav").c_str(), &st) == 0) {
                        panel::Play("/alarm/alarm.wav", true);
                    } else {
                        Application::GetInstance().Schedule([]() {
                            Application::GetInstance().PlaySound(Lang::Sounds::OGG_EXCLAMATION);
                        });
                    }
                }
                panel::ring_left--;
            }
        }
    }

public:
    CompactWifiBoard() : boot_button_(BOOT_BUTTON_GPIO) {
        panel::MountSd();
        panel::InitDevices();
        panel::InitReminders();
        panel::InitGuest();
        panel::RegisterTools();
        panel::RegisterMore();
        panel::StartPlayer();
        boot_button_.OnClick([this]() {
            if (panel::ring_left > 0 || panel::playing) {
                panel::ring_left = 0;
                panel::Stop();
                return;
            }
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) { EnterWifiConfigMode(); return; }
            app.ToggleChatState();
        });
        xTaskCreate(PanelTask, "panel", 8192, nullptr, 3, nullptr);
        xTaskCreate(panel::QuakeTask, "quake", 8192, nullptr, 2, nullptr);
    }

    virtual AudioCodec* GetAudioCodec() override {
        static PanelCodec codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT,
            AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN);
        return &codec;
    }
};

DECLARE_BOARD(CompactWifiBoard);
