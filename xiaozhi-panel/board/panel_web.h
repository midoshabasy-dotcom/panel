// صفحة تحكم محلية: http://<IP اللوحة>/  — محمية برقم سرى من /webpin.txt
#pragma once
#include <string>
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
}

}  // namespace panel
