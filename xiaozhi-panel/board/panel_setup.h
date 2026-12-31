// الإعدادات العامة وجهات الاتصال: /setup
#pragma once

namespace panel {

static const char SETUP_HTML[] = R"HTML(<!doctype html><html dir=rtl lang=ar><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>إعدادات اللوحة</title>
<style>*{box-sizing:border-box}body{margin:0;padding:12px;background:#0f172a;color:#e2e8f0;font:16px system-ui,Tahoma}a{color:#60a5fa}details{background:#1e293b;border-radius:14px;padding:12px;margin:8px 0}summary{font-weight:700}label{display:block;margin-top:8px;color:#94a3b8}input,textarea,button{font:inherit;width:100%;padding:10px;margin-top:6px;border-radius:10px;border:1px solid #334155;background:#0f172a;color:#e2e8f0}input[type=checkbox]{width:auto}button{border:0;background:#2563eb;color:#fff}pre{white-space:pre-wrap}a.m{display:block;background:#1e293b;border-radius:14px;padding:12px;margin:8px 0}.contact{display:grid;grid-template-columns:1fr 1fr;gap:6px;background:#0f172a;border:1px solid #334155;border-radius:10px;padding:8px;margin:8px 0}.contact input{min-width:0}.contact .wide{grid-column:1/-1}.contact button{background:#b91c1c}</style>
<a href="/">→ الرئيسية</a><h3>⚙️ إعدادات اللوحة</h3>
<a class=m href=/keys>🔑 مفاتيح الخدمات والروابط</a><a class=m href=/sip-account>📞 حساب SIP للمكالمات (زر مستقل)</a><a class=m href=/net>📶 إعدادات الشبكة</a><a class=m href=/relays>🔌 الريلايات</a>
<details open><summary>📖 القرآن الكريم</summary><div id=qbox></div></details>
<details><summary>🔊 المضخم ومستويات الصوت</summary><label>الصوت العام</label><input id=vol type=number min=0 max=100><label>أصوات وتسجيلات (القرآن والإذاعة والباقى من الصفحة الرئيسية)</label><input id=media type=number><label>المنبه</label><input id=alarm type=number><label>المكالمة</label><input id=call type=number><label>المنبه بعد (القيمة المحفوظة)</label><input id=alarm_to type=number><button id=sa>حفظ</button></details>
<details><summary>🎙️ إعدادات المايك والنداء والمكالمات</summary><p>كل إعدادات المايك والنداء والصوت مجمعة هنا. التغييرات تُحفظ تلقائياً، ويمكن استخدام زر الحفظ لتأكيد القيم الحالية.</p><div data-tune=mic></div></details>
<details><summary>⏺️ تسجيل تجربة</summary><button id=r1>تسجيل 10 ثوانى</button><button id=r0>إيقاف التسجيل</button></details>
<details><summary>🗣️ ألفاظ الأوامر الصوتية</summary><label>سطر لكل لفظ: اللفظ = الأمر. الحفظ بيستبدل المحفوظ كله.</label><textarea id=al rows=5 placeholder="نور الدنيا = شغل نور الصالة"></textarea><button id=sl>حفظ الألفاظ</button></details>
<details><summary>👥 جهات اتصال المكالمات والبريد</summary><p>ضيف أكتر من شخص. الاسم مطلوب، وحط حساب SIP للاتصال بالبُعد أو البريد للإيميل (وممكن الاتنين). كل صف بيتحفظ في contacts.json على SD.</p><div id=ct></div><button id=ca>＋ إضافة شخص</button><button id=sc>💾 حفظ جهات الاتصال على SD</button></details>
<details><summary>🔐 وضع الضيف</summary><label>الباسورد (4-8 أرقام)</label><input id=gp type=password inputmode=numeric><button id=g1>تشغيل وضع الضيف</button><button id=g0>إلغاؤه</button></details>
<details><summary>🗓️ التذكيرات والملاحظات</summary><input id=rt placeholder=التذكير maxlength=60><input id=ra type=datetime-local><button id=rb>إضافة تذكير</button><input id=nt placeholder="عنوان الملاحظة" maxlength=40><textarea id=nb rows=3></textarea><button id=ns>حفظ الملاحظة</button></details>
<details><summary>🧠 الذاكرة الدائمة</summary><input id=me placeholder="معلومة تتحفظ"><button id=mm>حفظ</button></details>
<details><summary>📋 المحفوظ حالياً</summary><pre id=ls></pre></details>
<details><summary>💾 إدارة الملفات وبطاقة SD</summary><button id=up>فوق</button><b id=cwd dir=ltr></b><div id=fl></div><input id=uf type=file><button id=ub>رفع الملف هنا</button></details>
<details><summary>⬆️ تحديث الجهاز</summary><input id=of type=file accept=.bin><button id=ob>تحديث</button></details>
<script>
let pin=sessionStorage.p||'1',dir='/';const $=id=>document.getElementById(id);
async function req(u,body,h){const r=await fetch(u,{method:'POST',headers:{'X-Pin':pin,...h},body});
if(r.status==401){const p=prompt('باسورد الضيف');if(p){pin=sessionStorage.p=p;return req(u,body,h)}}if(!r.ok){alert('فشل');throw 0}return r}
const send=async o=>{const j=await(await req('/settings',JSON.stringify(o))).json();alert(j.msg||(j.ok?'اتحفظ':'فشل'));load();return j};
const file=(f,o)=>confirm('هيستبدل المحفوظ. متأكد؟')&&send({file:f,value:JSON.stringify(o)});
const N=['media','alarm','call','alarm_to'];
async function load(){const s=await(await req('/api?do=state')).json();vol.value=s.vol;N.forEach(k=>window[k].value=s.audio[k]);ls.textContent=s.list}
const audio=()=>{const a={};N.forEach(k=>a[k]=+window[k].value);return send({audio:a})};
sa.onclick=async()=>{const v=+vol.value;await audio();send({volume:v})};
r1.onclick=()=>send({rec:'اختبار المايك',secs:10});r0.onclick=()=>send({recstop:true});
const lines=t=>t.value.split('\n').map(x=>x.trim()).filter(x=>x);
sl.onclick=()=>{const o={};lines(al).forEach(x=>{const[a,b]=x.split('=').map(y=>y.trim());if(a&&b)o[a]=b});if(Object.keys(o).length)file('aliases',o)};
function addContact(c={}){const row=document.createElement('div');row.className='contact';
const field=(key,placeholder,type='text',wide=false)=>{const i=document.createElement('input');i.dataset.key=key;i.placeholder=placeholder;i.type=type;i.value=c[key]||'';i.dir=key==='e'||key==='u'?'ltr':'auto';if(wide)i.className='wide';row.appendChild(i)};
field('n','الاسم');field('u','حساب SIP أو رقم/URI');field('e','البريد الإلكتروني','email',true);
const del=document.createElement('button');del.className='wide';del.textContent='حذف الشخص';del.onclick=()=>row.remove();row.appendChild(del);$('ct').appendChild(row)}
function contactValues(){return [...$('ct').querySelectorAll('.contact')].map(r=>{const o={};r.querySelectorAll('[data-key]').forEach(i=>o[i.dataset.key]=i.value.trim());return o}).filter(c=>c.n||c.u||c.e)}
async function loadContacts(){try{const outer=await(await req('/settings',JSON.stringify({get:true}))).json();const saved=outer.msg?JSON.parse(outer.msg):{};const a=Array.isArray(saved.contacts)?saved.contacts:[];$('ct').textContent='';if(a.length)a.forEach(addContact);else addContact()}catch{$('ct').textContent='';addContact()}}
$('ca').onclick=()=>addContact();$('sc').onclick=async()=>{const a=contactValues();if(!a.length)return alert('ضيف شخص واحد على الأقل');if(a.some(c=>!c.n||(!c.u&&!c.e)))return alert('كل شخص لازم له اسم، وحساب SIP أو بريد على الأقل');if(await file('contacts',a))loadContacts()};
async function bootContacts(){await loadContacts()};bootContacts();
g1.onclick=()=>send({guest:true,pass:gp.value});g0.onclick=()=>send({guest:false,pass:gp.value});
rb.onclick=()=>rt.value&&ra.value&&send({rem:rt.value,at:ra.value});ns.onclick=()=>nt.value&&nb.value&&send({note:nt.value,body:nb.value});mm.onclick=()=>me.value&&send({mem:me.value});
const fx=(op,p,b)=>req('/files?do='+op,b,{'X-Path':encodeURIComponent(p)}),join=n=>(dir=='/'?'':dir)+'/'+n;
const btn=(t,f)=>{const b=document.createElement('button');b.textContent=t;b.onclick=f;return b};
async function files(){const a=await(await fx('list',dir)).json();cwd.textContent=dir;fl.textContent='';a.forEach(f=>{const d=document.createElement('div');
if(f.d)d.append(btn('📁 '+f.n,()=>{dir=join(f.n);files()}));else d.append(btn('🗑️ '+f.n+' ('+f.s+')',async()=>{if(confirm('مسح '+f.n+'؟')){await fx('del',join(f.n));files()}}));fl.append(d)})}
up.onclick=()=>{dir=dir.slice(0,dir.lastIndexOf('/'))||'/';files()};
ub.onclick=async()=>{const f=uf.files[0];if(f&&confirm('رفع '+f.name+'؟')){await fx('put',join(f.name),f);files()}};
ob.onclick=async()=>{const f=of.files[0];if(f&&confirm('تحديث بالملف '+f.name+'؟')){await req('/ota',f);alert('تم، اللوحة هتعيد التشغيل')}};
load();files();
</script><script src=/qp.js></script><script src=/tune.js></script><script src=/icons.js></script></html>)HTML";

inline void RegisterSetupPage(httpd_handle_t server) {
    httpd_uri_t u = {};
    u.uri = "/setup"; u.method = HTTP_GET;
    u.handler = [](httpd_req_t* r) -> esp_err_t {
        httpd_resp_set_type(r, "text/html; charset=utf-8");
        return httpd_resp_send(r, SETUP_HTML, HTTPD_RESP_USE_STRLEN);
    };
    httpd_register_uri_handler(server, &u);
}

}  // namespace panel
