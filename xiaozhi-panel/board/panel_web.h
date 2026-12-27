// صفحة تحكم محلية: http://<IP اللوحة>/  — محمية برقم سرى من /webpin.txt
#pragma once
#include <string>
#include <cctype>
#include <cstdlib>
#include <dirent.h>
#include <vector>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "panel_devices.h"
#include "panel_reminders.h"
#include "panel_media.h"

namespace panel {

static const char kPage[] = R"HTML(<!doctype html><html dir="rtl" lang="ar"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>body{font-family:sans-serif;margin:12px}button{padding:12px;margin:4px;border-radius:8px;border:1px solid #888}
.on{background:#2a7;color:#fff}pre{white-space:pre-wrap}</style>
<h3>لوحة البيت</h3><div id="d"></div><button id="halt">إيقاف الصوت</button><pre id="l"></pre>
<input id="i" type="number" placeholder="رقم"><button id="del">مسح</button>
<h4>الإعدادات</h4><input id="c" type="number" min="1" max="15" placeholder="رقم الجهاز"><input id="m" placeholder="الاسم الجديد" maxlength="20"><button id="ren">تغيير</button>
<br><input id="t" type="password" placeholder="مفتاح Tavily"><button id="tv">حفظ</button>
<h4>ملفات الكارت</h4><div><button id="up">فوق</button> <b id="cwd" dir="ltr">/</b></div><div id="fl"></div>
<input id="uf" type="file"><button id="ub">رفع</button>
<h4>تحديث اللوحة (xiaozhi.bin)</h4><input id="of" type="file" accept=".bin"><button id="ob">تحديث</button>
<script>
let pin=sessionStorage.p||prompt('الرقم السرى')||'';sessionStorage.p=pin;
const api=async q=>{const r=await fetch('/api?'+q,{method:'POST',headers:{'X-Pin':pin}});
if(r.status==401){sessionStorage.removeItem('p');l.textContent='الرقم غلط، حدّث الصفحة';throw 0}return r.json()};
async function load(){const s=await api('do=state');d.textContent='';s.ch.forEach((c,n)=>{const b=document.createElement('button');
b.textContent=c.name;b.className=c.on?'on':'';b.onclick=async()=>{if(!confirm(c.name+'؟'))return;
await api('do=set&ch='+n+'&on='+(c.on?0:1));load()};d.appendChild(b)});l.textContent=s.list}
halt.onclick=()=>api('do=stop');del.onclick=async()=>{await api('do=del&id='+(+i.value));load()};load();
const save=async o=>{const r=await fetch('/settings',{method:'POST',headers:{'X-Pin':pin},body:JSON.stringify(o)});
alert(r.ok&&(await r.json()).ok?'اتحفظ':'فشل')};
ren.onclick=async()=>{await save({ch:+c.value-1,name:m.value});load()};tv.onclick=()=>{save({tavily:t.value.trim()});t.value=''};
let dir='/';
const fx=async(op,path,body)=>{const r=await fetch('/files?do='+op,{method:'POST',headers:{'X-Pin':pin,'X-Path':encodeURIComponent(path)},body});
if(!r.ok){alert('فشل');throw 0}return r};
const join=n=>(dir=='/'?'':dir)+'/'+n;
const mk=(text,fn)=>{const b=document.createElement('button');b.textContent=text;b.onclick=fn;return b};
async function files(){const a=await(await fx('list',dir)).json();cwd.textContent=dir;fl.textContent='';
a.forEach(f=>{const row=document.createElement('div');
if(f.d)row.append(mk(f.n+' /',()=>{dir=join(f.n);files()}));
else{row.append(f.n+' ('+f.s+') ',mk('تنزيل',async()=>{const u=URL.createObjectURL(await(await fx('get',join(f.n))).blob());
const x=document.createElement('a');x.href=u;x.download=f.n;x.click();setTimeout(()=>URL.revokeObjectURL(u),9000)}),
mk('مسح',async()=>{if(confirm('مسح '+f.n+'؟')){await fx('del',join(f.n));files()}}))}
fl.append(row)})}
up.onclick=()=>{dir=dir.slice(0,dir.lastIndexOf('/'))||'/';files()};
ub.onclick=async()=>{const f=uf.files[0];if(!f||!confirm('رفع '+f.name+'؟'))return;ub.disabled=true;
try{await fx('put',join(f.name),f)}finally{ub.disabled=false}files()};
files();
ob.onclick=async()=>{const f=of.files[0];if(!f||!confirm('تحديث بالملف '+f.name+'؟'))return;ob.disabled=true;
const r=await fetch('/ota',{method:'POST',headers:{'X-Pin':pin},body:f}).catch(()=>null);
alert(r&&r.ok?'تم، اللوحة هتعيد التشغيل':'فشل التحديث');ob.disabled=false};
</script></html>)HTML";

inline esp_err_t WebPage(httpd_req_t* r) {
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    return httpd_resp_send(r, kPage, HTTPD_RESP_USE_STRLEN);
}

inline bool WebAuth(httpd_req_t* r) {
    std::string pin = ReadText("/webpin.txt", 40);
    while (!pin.empty() && (unsigned char)pin.back() <= ' ') pin.pop_back();
    char given[40] = "";
    httpd_req_get_hdr_value_str(r, "X-Pin", given, sizeof(given));
    return pin.size() >= 4 && pin == given;
}

inline esp_err_t Deny(httpd_req_t* r) {
    vTaskDelay(pdMS_TO_TICKS(1000));      // يبطأ التخمين
    httpd_resp_set_status(r, "401 Unauthorized");
    return httpd_resp_send(r, "{}", 2);
}

// اسم قناة فى config.json من غير ما نضيع باقى الحقول
inline bool RenameChannel(int i, const std::string& name) {
    std::lock_guard<std::recursive_mutex> l(dev_mtx);
    if (i < 0 || i >= kCh || name.empty() || name.size() > 60) return false;
    cJSON* cfg = LoadJson("/config.json");
    struct stat st;
    if (!cfg && stat(Path("/config.json").c_str(), &st) == 0) return false;   // ملف بايظ: ما نكتبش فوقه
    if (!cfg) cfg = cJSON_CreateObject();
    cJSON* arr = cJSON_GetObjectItem(cfg, "commands");
    if (!arr) { arr = cJSON_CreateArray(); cJSON_AddItemToObject(cfg, "commands", arr); }
    while (cJSON_GetArraySize(arr) <= i) cJSON_AddItemToArray(arr, cJSON_CreateObject());
    cJSON* c = cJSON_GetArrayItem(arr, i);
    cJSON_DeleteItemFromObject(c, "name");
    cJSON_AddStringToObject(c, "name", name.c_str());
    bool ok = SaveJson("/config.json", cfg);
    cJSON_Delete(cfg);
    if (ok) ch_name[i] = name;
    return ok;
}

// الإعدادات: جسم الطلب JSON {"ch":0,"name":".."} أو {"tavily":".."}
inline esp_err_t WebSettings(httpd_req_t* r) {
    if (!WebAuth(r)) return Deny(r);
    char body[256] = "";
    if (r->content_len == 0 || r->content_len >= sizeof(body)) return ESP_FAIL;
    size_t got = 0;
    while (got < r->content_len) {
        int n = httpd_req_recv(r, body + got, r->content_len - got);
        if (n <= 0) return ESP_FAIL;
        got += n;
    }
    cJSON* j = cJSON_Parse(body);
    bool ok = false;
    if (j) {
        std::string key = Str(j, "tavily");
        if (!key.empty()) ok = WriteText("/tavily.txt", key);
        else if (cJSON_IsNumber(cJSON_GetObjectItem(j, "ch"))) ok = RenameChannel((int)Num(j, "ch"), Str(j, "name"));
        cJSON_Delete(j);
    }
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_send(r, ok ? "{\"ok\":true}" : "{\"ok\":false}", HTTPD_RESP_USE_STRLEN);
}

inline esp_err_t WebApi(httpd_req_t* r) {
    if (!WebAuth(r)) return Deny(r);
    char q[96] = "", act[8] = "", a[8] = "", b[4] = "";
    httpd_req_get_url_query_str(r, q, sizeof(q));
    httpd_query_key_value(q, "do", act, sizeof(act));
    std::string cmd = act;
    if (cmd == "set") {
        if (httpd_query_key_value(q, "ch", a, sizeof(a)) == ESP_OK &&
            httpd_query_key_value(q, "on", b, sizeof(b)) == ESP_OK) {
            int i = atoi(a);
            std::lock_guard<std::recursive_mutex> l(dev_mtx);
            if (i >= 0 && i < kCh) { off_at[i] = 0; SetCh(i, b[0] == '1'); }
        }
    } else if (cmd == "stop") {
        ring_left = 0;
        Stop();
    } else if (cmd == "del") {
        if (httpd_query_key_value(q, "id", a, sizeof(a)) == ESP_OK) Delete(atoi(a));
    }
    cJSON* j = cJSON_CreateObject();
    cJSON* arr = cJSON_CreateArray();
    cJSON_AddItemToObject(j, "ch", arr);
    for (int i = 0; i < kCh; i++) {
        cJSON* o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "name", std::string(ch_name[i]).c_str());
        cJSON_AddBoolToObject(o, "on", ch_on[i]);
        cJSON_AddItemToArray(arr, o);
    }
    std::string list = "التذكيرات:\n" + ListItems(0) + "\nالتسجيلات:\n" + ListItems(1) + "\nالملاحظات:\n" + ListItems(2) + "\nالذاكرة:\n" + ListItems(3);
    cJSON_AddStringToObject(j, "list", list.c_str());
    char* s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s) return ESP_FAIL;
    httpd_resp_set_type(r, "application/json");
    esp_err_t e = httpd_resp_send(r, s, HTTPD_RESP_USE_STRLEN);
    cJSON_free(s);
    return e;
}

// ---- مدير ملفات الكارت ----
inline std::string UrlDecode(const char* s) {
    std::string o;
    for (; *s; s++) {
        if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char h[3] = {s[1], s[2], 0};
            o += (char)strtol(h, nullptr, 16);
            s += 2;
        } else o += *s;
    }
    return o;
}

// يمنع الخروج من الكارت ولمس ملفات الأسرار
inline bool SafePath(const std::string& p) {
    if (p.empty() || p[0] != '/') return false;
    if (p == "/") return true;
    std::string part;
    for (size_t i = 1; i <= p.size(); i++) {
        if (i < p.size() && p[i] != '/') {
            unsigned char c = p[i];
            if (c < 32 || c == '\\' || c == ':') return false;
            part += (char)tolower(c);
            continue;
        }
        if (part.empty() || part.front() == ' ' || part.back() == ' ' || part.back() == '.') return false;
        if (part.rfind("webpin.", 0) == 0 || part.rfind("tavily.", 0) == 0 || part.rfind("smtp.", 0) == 0) return false;
        part.clear();
    }
    return true;
}

inline esp_err_t WebFiles(httpd_req_t* r) {
    if (!WebAuth(r)) return Deny(r);
    char q[32] = "", act[8] = "";
    std::vector<char> enc(768, 0), buf(1024);      // على الـ heap: حد الـ stack هنا 1536
    httpd_req_get_url_query_str(r, q, sizeof(q));
    httpd_query_key_value(q, "do", act, sizeof(act));
    if (httpd_req_get_hdr_value_str(r, "X-Path", enc.data(), enc.size()) != ESP_OK) return ESP_FAIL;
    std::string p = UrlDecode(enc.data()), cmd = act;
    if (!sd_ok || !SafePath(p)) return ESP_FAIL;
    std::string full = p == "/" ? std::string("/sdcard") : Path(p);

    if (cmd == "list") {
        DIR* d = opendir(full.c_str());
        if (!d) return ESP_FAIL;
        cJSON* arr = cJSON_CreateArray();
        int count = 0;
        while (dirent* e = readdir(d)) {
            std::string name = e->d_name;
            if (!SafePath("/" + name)) continue;
            struct stat st;
            if (stat((full + "/" + name).c_str(), &st) != 0) continue;
            cJSON* o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "n", name.c_str());
            cJSON_AddNumberToObject(o, "s", st.st_size);
            cJSON_AddBoolToObject(o, "d", S_ISDIR(st.st_mode));
            cJSON_AddItemToArray(arr, o);
            if (++count >= 200) break;
        }
        closedir(d);
        char* s = cJSON_PrintUnformatted(arr);
        cJSON_Delete(arr);
        if (!s) return ESP_FAIL;
        httpd_resp_set_type(r, "application/json");
        esp_err_t res = httpd_resp_send(r, s, HTTPD_RESP_USE_STRLEN);
        cJSON_free(s);
        return res;
    }
    if (cmd == "get") {
        FILE* f = fopen(full.c_str(), "rb");
        if (!f) return ESP_FAIL;
        httpd_resp_set_type(r, "application/octet-stream");
        size_t n;
        esp_err_t res = ESP_OK;
        while (res == ESP_OK && (n = fread(buf.data(), 1, buf.size(), f)) > 0) res = httpd_resp_send_chunk(r, buf.data(), n);
        fclose(f);
        return res == ESP_OK ? httpd_resp_send_chunk(r, nullptr, 0) : ESP_FAIL;
    }
    if (p == "/") return ESP_FAIL;
    if (cmd == "del") {
        if (remove(full.c_str()) != 0) return ESP_FAIL;
        return httpd_resp_send(r, "{}", 2);
    }
    if (cmd == "put") {
        std::string part = full + ".part";
        FILE* f = fopen(part.c_str(), "wb");
        if (!f) return ESP_FAIL;
        size_t left = r->content_len;
        int timeouts = 0;
        while (left > 0) {
            int n = httpd_req_recv(r, buf.data(), left < buf.size() ? left : buf.size());
            if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
            if (n <= 0 || fwrite(buf.data(), 1, n, f) != (size_t)n) break;
            left -= n;
        }
        bool ok = fclose(f) == 0 && left == 0;
        if (ok) {
            struct stat st;
            if (stat(full.c_str(), &st) == 0) {      // نسيب نسخة من القديم
                std::string old = full + ".old";
                remove(old.c_str());
                ok = rename(full.c_str(), old.c_str()) == 0;
            }
            ok = ok && rename(part.c_str(), full.c_str()) == 0;
        }
        if (!ok) { remove(part.c_str()); return ESP_FAIL; }
        return httpd_resp_send(r, "{}", 2);
    }
    return ESP_FAIL;
}

// تحديث الفيرموير: ملف التطبيق xiaozhi.bin مش merged-binary.bin
inline esp_err_t WebOta(httpd_req_t* r) {
    if (!WebAuth(r)) return Deny(r);
    const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
    if (!part || r->content_len < 1024 || r->content_len > part->size) return ESP_FAIL;
    esp_ota_handle_t h = 0;
    std::vector<char> buf(1024);
    size_t left = r->content_len, have = 0;
    int timeouts = 0;
    bool first = true, ok = true;
    while (ok && left > 0) {
        size_t room = buf.size() - have;
        int n = httpd_req_recv(r, buf.data() + have, left < room ? left : room);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
        if (n <= 0) { ok = false; break; }
        have += n;
        left -= n;
        if (have < buf.size() && left > 0) continue;
        if (first) {
            // علامة وصف التطبيق عند 32: ترفض الملف المدمج وأى ملف غلط
            static const unsigned char magic[4] = {0x32, 0x54, 0xCD, 0xAB};
            ok = (unsigned char)buf[0] == 0xE9 && memcmp(buf.data() + 32, magic, 4) == 0 &&
                 esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &h) == ESP_OK;
            first = false;
        }
        ok = ok && esp_ota_write(h, buf.data(), have) == ESP_OK;
        have = 0;
    }
    if (ok) ok = esp_ota_end(h) == ESP_OK && esp_ota_set_boot_partition(part) == ESP_OK;
    else if (h) esp_ota_abort(h);
    if (!ok) return ESP_FAIL;
    httpd_resp_send(r, "{}", 2);
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
    return ESP_OK;
}

// بعد ما الشبكة تشتغل (الساعة اتظبطت)، عشان ما نتعارضش مع صفحة إعداد الواى فاى
inline void StartWeb(bool allowed) {
    static httpd_handle_t server = nullptr;
    if (!allowed) {                      // وضع إعداد الواى فاى محتاج البورت 80
        if (server) { httpd_stop(server); server = nullptr; }
        return;
    }
    if (server) return;
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 8192;
    if (httpd_start(&server, &c) != ESP_OK) { server = nullptr; return; }
    httpd_uri_t page = {};
    page.uri = "/"; page.method = HTTP_GET; page.handler = WebPage;
    httpd_register_uri_handler(server, &page);
    httpd_uri_t api = {};
    api.uri = "/api"; api.method = HTTP_POST; api.handler = WebApi;
    httpd_register_uri_handler(server, &api);
    httpd_uri_t set = {};
    set.uri = "/settings"; set.method = HTTP_POST; set.handler = WebSettings;
    httpd_register_uri_handler(server, &set);
    httpd_uri_t files = {};
    files.uri = "/files"; files.method = HTTP_POST; files.handler = WebFiles;
    httpd_register_uri_handler(server, &files);
    httpd_uri_t ota = {};
    ota.uri = "/ota"; ota.method = HTTP_POST; ota.handler = WebOta;
    httpd_register_uri_handler(server, &ota);
}

}  // namespace panel
