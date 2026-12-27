#pragma once
#include <functional>
#include <string>
#include "mcp_server.h"
#include "panel_devices.h"
#include "panel_reminders.h"
#include "panel_media.h"
#include "panel_info.h"
#include "panel_extra.h"
#include "panel_rec.h"
#include "panel_more.h"

namespace panel {

// فى وضع الضيف: المعلومات والإيقاف بس
inline void AddGuarded(const std::string& name, const std::string& desc, const PropertyList& props,
                       std::function<ReturnValue(const PropertyList&)> cb) {
    bool open = name == "self.media.stop" || name == "self.reminder.stop" || name == "self.clock.now" ||
                name.rfind("self.info.", 0) == 0 || name.rfind("self.guest.", 0) == 0;
    McpServer::GetInstance().AddTool(name, desc, props, [open, cb](const PropertyList& p) -> ReturnValue {
        if (!open && guest_on) return std::string("وضع الضيف شغال، الأمر ده ممنوع");
        return cb(p);
    });
}

inline void RegisterTools() {
    std::string names;
    for (int i = 0; i < kCh; i++) names += std::to_string(i + 1) + "=" + ch_name[i] + "، ";

    AddGuarded("self.panel.devices", "حالة كل الأجهزة.", PropertyList(),
        [](const PropertyList&) -> ReturnValue {
            std::string s;
            for (int i = 0; i < kCh; i++)
                s += std::to_string(i + 1) + " " + ch_name[i] + (ch_on[i] ? ": شغال\n" : ": مقفول\n");
            return s;
        });
    AddGuarded("self.panel.set_device",
        "تشغيل/فتح (on=true) أو إطفاء/قفل جهاز. after_minutes=0 للتنفيذ حالا، أو عدد دقايق للتأجيل. "
        "الأرقام: " + names,
        PropertyList({Property("channel", kPropertyTypeInteger, 1, kCh),
                      Property("on", kPropertyTypeBoolean),
                      Property("after_minutes", kPropertyTypeInteger, 0, 0, 2880)}),
        [](const PropertyList& p) -> ReturnValue {
            std::lock_guard<std::recursive_mutex> l(dev_mtx);
            int i = p["channel"].value<int>() - 1;
            int m = p["after_minutes"].value<int>();
            off_at[i] = m * 60;
            timer_target[i] = p["on"].value<bool>();
            if (!m) SetCh(i, timer_target[i]);
            return true;
        });
    AddGuarded("self.panel.all_off", "إطفاء وقفل كل الأجهزة.", PropertyList(),
        [](const PropertyList&) -> ReturnValue {
            std::lock_guard<std::recursive_mutex> l(dev_mtx);
            for (int i = 0; i < kCh; i++) { off_at[i] = 0; SetCh(i, false, false); }
            SaveState();
            return true;
        });

    AddGuarded("self.clock.now", "الوقت والتاريخ فى القاهرة. استخدمها قبل أى منبه أو تذكير.",
        PropertyList(), [](const PropertyList&) -> ReturnValue {
            return Now() ? Fmt(Now()) : std::string("الساعة لسه ما اتظبطتش");
        });
    AddGuarded("self.reminder.add",
        "منبه أو تذكير. datetime بتوقيت القاهرة بصيغة YYYY-MM-DD HH:MM. "
        "alarm=true للمنبه. repeat_hours: 0 مرة واحدة، 12 للدوا كل 12 ساعة، 24 يوميا.",
        PropertyList({Property("text", kPropertyTypeString),
                      Property("datetime", kPropertyTypeString),
                      Property("alarm", kPropertyTypeBoolean, false),
                      Property("repeat_hours", kPropertyTypeInteger, 0, 0, 744)}),
        [](const PropertyList& p) -> ReturnValue {
            struct tm tm = {};
            if (sscanf(p["datetime"].value<std::string>().c_str(), "%d-%d-%d %d:%d",
                       &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min) != 5)
                return std::string("فشل: صيغة الوقت غلط");
            tm.tm_year -= 1900; tm.tm_mon -= 1; tm.tm_isdst = -1;
            int64_t due = mktime(&tm);
            if (!Now() || due <= Now()) return std::string("فشل: الساعة مش مظبوطة أو الميعاد فات");
            int id = AddItem(0, due, p["text"].value<std::string>(), p["alarm"].value<bool>(),
                             p["repeat_hours"].value<int>() * 3600);
            return id ? "اتحفظ برقم " + std::to_string(id) : std::string("فشل الحفظ على الكارت");
        });
    AddGuarded("self.reminder.list", "كل المنبهات والتذكيرات.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return ListItems(0); });
    AddGuarded("self.reminder.stop", "إيقاف رنين المنبه الحالى.", PropertyList(),
        [](const PropertyList&) -> ReturnValue {
            ring_left = 0;
            if (playing_alarm) Stop();
            return true;
        });
    AddGuarded("self.saved.delete", "مسح منبه أو تذكير أو ملاحظة برقمه.",
        PropertyList({Property("id", kPropertyTypeInteger, 1, 65535)}),
        [](const PropertyList& p) -> ReturnValue { return Delete(p["id"].value<int>()); });

    AddGuarded("self.note.add", "حفظ ملاحظة.",
        PropertyList({Property("title", kPropertyTypeString), Property("body", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue {
            std::string body = p["body"].value<std::string>();
            if (body.size() > 6000) return std::string("فشل: الملاحظة طويلة");
            std::lock_guard<std::recursive_mutex> l(rem_mtx);
            mkdir(Path("/rec").c_str(), 0775);
            int id = AddItem(2, 0, p["title"].value<std::string>(), false, 0);
            if (!id) return std::string("فشل الحفظ");
            if (!WriteText("/rec/n" + std::to_string(id) + ".txt", body)) {
                Delete(id);
                return std::string("فشل الحفظ");
            }
            return "اتحفظت برقم " + std::to_string(id);
        });
    AddGuarded("self.note.list", "عناوين الملاحظات.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return ListItems(2); });
    AddGuarded("self.note.read", "قراءة ملاحظة برقمها.",
        PropertyList({Property("id", kPropertyTypeInteger, 1, 65535)}),
        [](const PropertyList& p) -> ReturnValue {
            std::string s = ReadText("/rec/n" + std::to_string(p["id"].value<int>()) + ".txt", 6000);
            return s.empty() ? std::string("مش لاقيها") : s;
        });
    AddGuarded("self.media.quran", "تشغيل سورة (رقمها 1-114) بصوت قارئ. reciter = جزء من اسم القارئ بالعربى.",
        PropertyList({Property("reciter", kPropertyTypeString), Property("surah", kPropertyTypeInteger, 1, 114)}),
        [](const PropertyList& p) -> ReturnValue {
            return PlayQuran(p["reciter"].value<std::string>(), p["surah"].value<int>());
        });
    AddGuarded("self.media.quran_radio", "إذاعة القرآن: القاهرة أو السعودية أو الجزائر.",
        PropertyList({Property("country", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue { return PlayRadio(p["country"].value<std::string>()); });
    AddGuarded("self.media.shaarawy",
        "تفسير الشعراوى. surah رقم السورة، ayah رقم الآية أو 0، part رقم الحلقة لو فيه أكتر من واحدة.",
        PropertyList({Property("surah", kPropertyTypeInteger, 1, 114),
                      Property("ayah", kPropertyTypeInteger, 0, 0, 286),
                      Property("part", kPropertyTypeInteger, 1, 1, 200)}),
        [](const PropertyList& p) -> ReturnValue {
            return Shaarawy(p["surah"].value<int>(), p["ayah"].value<int>(), p["part"].value<int>());
        });
    AddGuarded("self.media.shaarawy_next", "حلقة الشعراوى التالية.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return ShaarawyNext(); });
    AddGuarded("self.media.animal_sound", "صوت حيوان أو طائر من الكارت. animal = اسمه بالعربى.",
        PropertyList({Property("animal", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue { return PlayAnimal(p["animal"].value<std::string>()); });
    AddGuarded("self.media.stop", "إيقاف أى صوت شغال.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { Stop(); return true; });

    AddGuarded("self.recording.list", "تسجيلاتك الصوتية المحفوظة.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return ListItems(1); });
    AddGuarded("self.recording.play", "تشغيل تسجيل صوتى برقمه.",
        PropertyList({Property("id", kPropertyTypeInteger, 1, 65535)}),
        [](const PropertyList& p) -> ReturnValue {
            Play("/rec/m" + std::to_string(p["id"].value<int>()) + ".wav");
            return true;
        });

    AddGuarded("self.prayer.times", "مواقيت الصلاة بالقاهرة. days=0 النهارده، 1 بكرة.",
        PropertyList({Property("days", kPropertyTypeInteger, 0, 0, 30)}),
        [](const PropertyList& p) -> ReturnValue {
            if (!Now()) return std::string("الساعة لسه ما اتظبطتش");
            const char* n[6] = {"الفجر", "الشروق", "الظهر", "العصر", "المغرب", "العشاء"};
            std::string s;
            for (int w = 0; w < 6; w++) s += std::string(n[w]) + " " + Fmt(PrayerEpoch(p["days"].value<int>(), w)) + "\n";
            return s;
        });
    AddGuarded("self.prayer.alarm",
        "منبه مربوط بصلاة. prayer: 0 فجر، 1 شروق، 2 ظهر، 3 عصر، 4 مغرب، 5 عشاء. "
        "offset_minutes سالب = قبل الصلاة. بيتظبط لأقرب ميعاد جاى.",
        PropertyList({Property("prayer", kPropertyTypeInteger, 0, 5),
                      Property("offset_minutes", kPropertyTypeInteger, 0, -180, 180)}),
        [](const PropertyList& p) -> ReturnValue {
            if (!Now()) return std::string("الساعة لسه ما اتظبطتش");
            for (int d = 0; d < 3; d++) {
                int64_t due = PrayerEpoch(d, p["prayer"].value<int>()) + p["offset_minutes"].value<int>() * 60;
                if (due <= Now()) continue;
                return AddItem(0, due, "منبه الصلاة", true, 0) ? "المنبه " + Fmt(due) : std::string("فشل الحفظ");
            }
            return std::string("فشل");
        });

    AddGuarded("self.info.weather",
        "طقس مدينة الشروق النهارده (JSON). انطق الحرارة والرياح وانصح بلبس مناسب.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return Weather(); });
    AddGuarded("self.info.news",
        "10 عناوين أخبار. section: urgent, accidents, governorates, sports, economy (اليوم السابع) أو bbc أو aljazeera. "
        "from=0 وبعدين 10 لو المستخدم قال كمل.",
        PropertyList({Property("section", kPropertyTypeString), Property("from", kPropertyTypeInteger, 0, 0, 90)}),
        [](const PropertyList& p) -> ReturnValue {
            return News(p["section"].value<std::string>(), p["from"].value<int>());
        });

    AddGuarded("self.info.matches",
        "ماتشات ونتايج الكورة. league: egy.1 المصرى، eng.1 الإنجليزى، esp.1 الإسبانى، ita.1 الإيطالى، "
        "ksa.1 السعودى، uefa.champions، caf.champions. date بصيغة YYYYMMDD أو فاضى للحالى. المواعيد UTC حولها للقاهرة.",
        PropertyList({Property("league", kPropertyTypeString), Property("date", kPropertyTypeString, std::string(""))}),
        [](const PropertyList& p) -> ReturnValue {
            return Matches(p["league"].value<std::string>(), p["date"].value<std::string>());
        });
    AddGuarded("self.info.search", "بحث على الويب عن معلومة حديثة.",
        PropertyList({Property("query", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue { return WebSearch(p["query"].value<std::string>()); });
    AddGuarded("self.info.earthquakes", "الزلازل القريبة من الشروق خلال آخر 24 ساعة.", PropertyList(),
        [](const PropertyList&) -> ReturnValue {
            std::string s = Quakes("2.5_day.geojson", nullptr);
            return s.empty() ? std::string("مش قادر أجيب البيانات") : s;
        });
    AddGuarded("self.guest.on", "تشغيل وضع الضيف. password أرقام، مطلوب أول مرة بس.",
        PropertyList({Property("password", kPropertyTypeString, std::string(""))}),
        [](const PropertyList& p) -> ReturnValue { return GuestOn(p["password"].value<std::string>()); });
    AddGuarded("self.guest.off",
        "إلغاء وضع الضيف. password أرقام المستخدم قالها بنفسه، ما تخمنهاش.",
        PropertyList({Property("password", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue { return GuestOff(p["password"].value<std::string>()); });

    AddGuarded("self.recording.start", "تسجيل رسالة صوتية جديدة بمايك اللوحة.",
        PropertyList({Property("title", kPropertyTypeString), Property("seconds", kPropertyTypeInteger, 20, 3, 60)}),
        [](const PropertyList& p) -> ReturnValue {
            return RecStart(p["title"].value<std::string>(), p["seconds"].value<int>());
        });
    AddGuarded("self.quran.ayah",
        "آية واحدة بصوت الحصرى للتحفيظ. شغلها وسيب المستخدم يردد، وكررها أو انتقل للى بعدها لما يطلب.",
        PropertyList({Property("surah", kPropertyTypeInteger, 1, 114), Property("ayah", kPropertyTypeInteger, 1, 286)}),
        [](const PropertyList& p) -> ReturnValue {
            char u[80];
            snprintf(u, sizeof(u), "https://everyayah.com/data/Husary_128kbps/%03d%03d.mp3",
                     p["surah"].value<int>(), p["ayah"].value<int>());
            Play(u);
            return true;
        });

    AddGuarded("self.media.station",
        "تشغيل إذاعة (نجوم إف إم، بى بى سى) أو صوت طائر أو حيوان من النت بالاسم العربى. للقرآن استخدم أدوات القرآن.",
        PropertyList({Property("name", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue { return PlayStation(p["name"].value<std::string>()); });
    AddGuarded("self.info.prices", "سعر الدولار والريال واليورو وجرام الذهب بالجنيه المصرى.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return Prices(); });
    AddGuarded("self.info.wikipedia", "ملخص من ويكيبيديا العربية.",
        PropertyList({Property("query", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue { return Wikipedia(p["query"].value<std::string>()); });
    AddGuarded("self.memory.add", "احفظ معلومة دائمة لما المستخدم يقول: افتكر أو احفظ إن ...",
        PropertyList({Property("text", kPropertyTypeString)}),
        [](const PropertyList& p) -> ReturnValue {
            return AddItem(3, 0, p["text"].value<std::string>(), false, 0) ? std::string("اتحفظت")
                                                                           : std::string("الحفظ فشل أو الذاكرة اتملت");
        });
    AddGuarded("self.memory.list", "المعلومات المحفوظة. نادها لما المستخدم يسأل عن حاجة قالها قبل كده.", PropertyList(),
        [](const PropertyList&) -> ReturnValue { return ListItems(3); });
    AddGuarded("self.memory.delete", "مسح معلومة محفوظة برقمها من القايمة.",
        PropertyList({Property("id", kPropertyTypeInteger)}),
        [](const PropertyList& p) -> ReturnValue {
            return Delete(p["id"].value<int>()) ? std::string("اتمسحت") : std::string("مش لاقيها");
        });
}

}  // namespace panel
