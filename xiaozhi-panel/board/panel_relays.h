// صفحة الريلايات والمخارج (زى السوفت القديم): /relays
#pragma once

namespace panel {

static const char RELAYS_HTML[] = R"HTML(<!doctype html><html dir=rtl lang=ar><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>الريلايات والمخارج</title>
<style>body{margin:0;padding:12px;background:#0f172a;color:#e2e8f0;font:16px system-ui,Tahoma}h3{margin:4px 0}a{color:#60a5fa}.hint{color:#94a3b8;margin:8px 0}
.c{background:#1e293b;border-radius:14px;padding:10px;margin:8px 0;display:flex;gap:8px;align-items:center}input,select{font:inherit;padding:9px;border-radius:10px;border:1px solid #334155;background:#0f172a;color:#e2e8f0}input{flex:1;min-width:0}
button{font:inherit;width:100%;padding:12px;border:0;border-radius:12px;color:#fff;margin-top:8px;background:#2563eb}</style>
<a href="/">→ الرئيسية</a><h3>🔌 صفحة الريلايات والمخارج</h3><div class=hint>تغيير أسماء المخارج وأطراف GPIO وحفظ الإعدادات. لا تغيّر GPIO قبل مراجعة مخطط اللوحة.</div>
<div id=g></div><button onclick="save()">💾 حفظ على SD</button><button style="background:#d97706" onclick="act('off')">🔌 قفل الكل</button><button style="background:#dc2626" onclick="if(confirm('مسح كل الإعدادات؟'))act('reset')">🗑️ مسح</button><div class=hint id=m></div>
<script>
const $=i=>document.getElementById(i);let pin=sessionStorage.p||'1',D;
async function api(q,body){const r=await fetch('/relays?do='+q,{method:'POST',headers:{'X-Pin':pin},body});
if(r.status==401){const p=prompt('الرقم السرى');if(p){pin=sessionStorage.p=p;return api(q,body)}}if(!r.ok)throw 0;return r.json()}
function draw(){$('g').innerHTML='';D.ch.forEach((c,i)=>{const d=document.createElement('div');d.className='c';d.append(i+1);
const n=document.createElement('input');n.id='n'+i;n.value=c.name;n.maxLength=20;const s=document.createElement('select');s.id='p'+i;
(i<10?D.pins:[c.pin]).forEach(p=>s.add(new Option('GPIO '+p,p)));s.value=c.pin;s.disabled=i>=10;d.append(n,s);$('g').append(d)})}
const load=()=>api('load').then(j=>{D=j;draw()}).catch(()=>$('m').textContent='⚠️ فشل التحميل');
async function save(){const c=D.ch.map((x,i)=>({name:$('n'+i).value.trim()||x.name,pin:+$('p'+i).value}));
if(new Set(c.map(x=>x.pin)).size<c.length){$('m').textContent='❌ GPIO مكرر';return}
try{await api('save',JSON.stringify({commands:c}));$('m').textContent='💾 تم. تغيير GPIO يتطبق بعد إعادة التشغيل';load()}catch(e){$('m').textContent='❌ فشل'}}
const act=q=>api(q).then(()=>$('m').textContent=q=='off'?'✅ الكل اتقفل':'✅ اتمسح. أعد التشغيل').catch(()=>$('m').textContent='❌ فشل');
load();
</script></html>)HTML";

inline esp_err_t WebRelaysPage(httpd_req_t* r) {
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    return httpd_resp_send(r, RELAYS_HTML, HTTPD_RESP_USE_STRLEN);
}

inline bool SaveRelays(const char* body) {
    cJSON* in = cJSON_Parse(body);
    cJSON* src = cJSON_GetObjectItem(in, "commands");
    bool ok = cJSON_GetArraySize(src) == kCh;
    for (int i = 0; ok && i < kCh; i++) {
        cJSON* c = cJSON_GetArrayItem(src, i);
        cJSON* n = cJSON_GetObjectItem(c, "name");
        cJSON* p = cJSON_GetObjectItem(c, "pin");
        ok = cJSON_IsString(n) && n->valuestring[0] && strlen(n->valuestring) <= 60 && cJSON_IsNumber(p);
        bool allowed = false;
        if (ok && i < 10)
            for (int k = 0; k < 10; k++) allowed |= kPin[k] == p->valueint;
        else if (ok)
            allowed = p->valueint == kPin[i];
        ok = ok && allowed;
        for (int k = 0; ok && k < i; k++)
            ok = cJSON_GetObjectItem(cJSON_GetArrayItem(src, k), "pin")->valueint != p->valueint;
    }
    if (ok) {
        cJSON* cfg = LoadJson("/config.json");
        if (!cfg) cfg = cJSON_CreateObject();
        cJSON_DeleteItemFromObject(cfg, "commands");
        cJSON_AddItemToObject(cfg, "commands", cJSON_Duplicate(src, true));
        ok = SaveJson("/config.json", cfg);
        cJSON_Delete(cfg);
        if (ok)
            for (int i = 0; i < kCh; i++)
                ch_name[i] = cJSON_GetObjectItem(cJSON_GetArrayItem(src, i), "name")->valuestring;
    }
    cJSON_Delete(in);
    return ok;
}

inline esp_err_t WebRelays(httpd_req_t* r) {
    if (!WebAuth(r)) return Deny(r);
    char q[32] = "", op[8] = "";
    httpd_req_get_url_query_str(r, q, sizeof(q));
    httpd_query_key_value(q, "do", op, sizeof(op));
    std::lock_guard<std::recursive_mutex> l(dev_mtx);
    bool ok = true;
    if (!strcmp(op, "save")) {
        std::string body;
        char buf[256];
        ok = r->content_len > 0 && r->content_len < 4096;
        while (ok && body.size() < r->content_len) {
            int n = httpd_req_recv(r, buf, sizeof(buf));
            if (n <= 0) ok = false;
            else body.append(buf, n);
        }
        ok = ok && SaveRelays(body.c_str());
    } else if (!strcmp(op, "off")) {
        for (int i = 0; i < kCh; i++) { off_at[i] = 0; SetCh(i, false); }
    } else if (!strcmp(op, "reset")) {
        remove(Path("/config.json").c_str());
    }
    if (!ok) return httpd_resp_send_500(r);
    cJSON* j = cJSON_CreateObject();
    cJSON* pins = cJSON_AddArrayToObject(j, "pins");
    for (int k = 0; k < 10; k++) cJSON_AddItemToArray(pins, cJSON_CreateNumber(kPin[k]));
    cJSON* ch = cJSON_AddArrayToObject(j, "ch");
    for (int i = 0; i < kCh; i++) {
        cJSON* c = cJSON_CreateObject();
        cJSON_AddStringToObject(c, "name", ch_name[i].c_str());
        cJSON_AddNumberToObject(c, "pin", ch_pin[i]);
        cJSON_AddItemToArray(ch, c);
    }
    char* out = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!out) return ESP_FAIL;
    httpd_resp_set_type(r, "application/json");
    esp_err_t err = httpd_resp_send(r, out, HTTPD_RESP_USE_STRLEN);
    cJSON_free(out);
    return err;
}

inline void RegisterRelays(httpd_handle_t server) {
    httpd_uri_t u = {};
    u.uri = "/relays"; u.method = HTTP_GET; u.handler = WebRelaysPage;
    httpd_register_uri_handler(server, &u);
    u.method = HTTP_POST; u.handler = WebRelays;
    httpd_register_uri_handler(server, &u);
}

}  // namespace panel
