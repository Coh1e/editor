import start from "./app.js";
const wasm = await start();
const main = document.querySelector("main");
const toggle = document.querySelector("#source");
const status = document.querySelector("output");
const input = document.querySelector("input");
const tr=(en,cn)=>localStorage.getItem("explorer.language")==="zh"?cn:en;
const language=document.createElement("button");
document.querySelector("header").append(language);
function translate(){
    document.documentElement.lang=tr("en","zh-CN");
    language.textContent=tr("简体中文","English");
    document.querySelector("#save").textContent=tr("Save","保存");
    document.querySelector("#copy").textContent=tr("Download copy","下载副本");
    document.querySelector("#query").placeholder=tr("Find","查找");
    document.querySelector("#replacement").placeholder=tr("Replace with","替换为");
    document.querySelector("#replace").textContent=tr("Replace","替换");
    document.querySelector("#folder").textContent=tr("Notes","笔记");
    document.querySelector("#filter").placeholder=tr("Filter notes","筛选笔记");
    document.querySelector("#content").textContent=tr("Text","正文");
    document.querySelector("#incoming").textContent=tr("Backlinks","入链");
    document.querySelector("#graph").textContent=tr("Local graph","局部关联图");
    document.querySelector("#dark+span").textContent=tr("Dark","深色");
    document.querySelector("#rich+span").textContent=tr("Math and diagrams","公式与图表");
    document.querySelector("#line").textContent=tr("Go to line","跳转行号");
    document.querySelector("#return").textContent=tr("Back","返回");
    document.querySelector("#restore").textContent=tr("Restore tabs","恢复标签");
    document.querySelector("#create").textContent=tr("New","新建");
    document.querySelector("#saveAs").textContent=tr("Save as","另存为");
    document.querySelector("#clipCopy").textContent=tr("Copy","复制");
    document.querySelector("#clipPaste").textContent=tr("Paste","粘贴");
    document.querySelector("#open").textContent=tr("Open","打开");
    toggle.textContent=source?tr("Preview","预览"):tr("Source","源码");
}
language.onclick=()=>{
    localStorage.setItem("explorer.language",tr("zh","en"));
    translate();styleReading();if(session)refresh();
};
window.addEventListener("storage",event=>{
    if(event.key==="explorer.language"){
        translate();styleReading();if(session)refresh();
    }
});
const urls = new Set();
let revision=0, text="", root=null, dir=[], source=false;
translate();
function render(input) {
    const bytes=new TextEncoder().encode(input);
    const ptr=wasm._malloc(bytes.length+1);
    if (!ptr) throw Error(tr("Out of memory","内存不足"));
    let result;
    try {
        wasm.HEAPU8.set(bytes,ptr);
        result=wasm._render(ptr,bytes.length);
        if (!result) throw Error(tr("Cannot render this document","无法渲染文档"));
        return wasm.UTF8ToString(result);
    } finally { wasm._free(ptr); if (result) wasm._free(result); }
}
async function local(path) {
    if (!root || /^[a-z]+:|^[/\\]/i.test(path)) throw Error(tr("Choose the file to grant access.","请选择文件以授权访问。"));
    const parts=dir.slice();
    for (const name of decodeURIComponent(path).split("/")) {
        if (name==="..") {
            if (!parts.length) throw Error(tr("Outside this folder. Use Open to grant access.","超出当前目录，请点击打开以授权访问。"));
            parts.pop();
        } else if (name && name!==".") parts.push(name);
    }
    const name=parts.pop();
    let folder=root;
    for (const part of parts) folder=await folder.getDirectoryHandle(part);
    const handle=await folder.getFileHandle(name);
    return {handle,file:await handle.getFile(),dir:parts};
}
function jump(hash) {
    if (hash) document.getElementById(decodeURIComponent(hash))?.scrollIntoView();
}
function highlight(code) {
    const pattern=/\b(?:const|let|function|return|if|else|for|while|class|import|from|int|void|static|def|true|false|null|struct|unsigned|break|continue)\b/g;
    const value=code.textContent;
    if (value.length>1048576) return;
    let offset=0;
    code.replaceChildren();
    for (const match of value.matchAll(pattern)) {
        const span=document.createElement("span");
        span.className="keyword"; span.textContent=match[0];
        code.append(value.slice(offset,match.index),span);
        offset=match.index+match[0].length;
    }
    code.append(value.slice(offset));
}
const ui=id=>document.getElementById(id);
const outline=ui("outline"),wrap=ui("wrap");
function styleReading(delta=0){
    const key=source?"reader.text.size":"reader.markdown.size";
    const size=Math.max(13,Math.min(24,(Number(localStorage.getItem(key))||(source?16:18))+delta));
    if(delta)localStorage.setItem(key,String(size));
    ui("size").textContent=size+" px";
    ui("wrapLabel").hidden=!source||active?.numbers;
    ui("toc").textContent=tr("Contents","目录")+" t";
    toggle.textContent=(source?tr("Mixed","混合"):tr("Source","源码"))+" s";
    ui("keys").setAttribute("aria-label",tr("Keyboard shortcuts","快捷键帮助"));
    ui("wrapLabel").querySelector("span").textContent=tr("Wrap","换行");
    wrap.checked=localStorage.getItem("reader.text.wrap")!=="0";
    const el=source?ui("plain"):main;
    if(!el)return;
    el.style.fontSize=size+"px";
    if(source)el.style.whiteSpace=wrap.checked&&!active.numbers?"pre-wrap":"pre";
}
function keepPosition(change){
    const blocks=()=>[...main.children];
    const before=blocks(),index=before.findIndex(el=>el.getBoundingClientRect().bottom>0);
    const top=index<0?0:before[index].getBoundingClientRect().top;
    const ratio=scrollY/Math.max(1,document.documentElement.scrollHeight-innerHeight);
    change();
    const after=blocks();
    if(before.length===after.length&&after[index])window.scrollBy(0,after[index].getBoundingClientRect().top-top);
    else window.scrollTo(0,ratio*(document.documentElement.scrollHeight-innerHeight));
}
ui("less").onclick=()=>keepPosition(()=>styleReading(-1));
ui("more").onclick=()=>keepPosition(()=>styleReading(1));
wrap.onchange=()=>keepPosition(()=>{localStorage.setItem("reader.text.wrap",wrap.checked?"1":"0");styleReading()});
ui("toc").onclick=()=>{
    outline.replaceChildren();
    const add=(label,fn,depth=0)=>{
        const b=document.createElement("button");b.textContent=label;b.style.paddingLeft=depth+"em";
        b.onclick=()=>{outline.close();fn()};outline.append(b);
    };
    add(tr("Close","关闭"),()=>{});
    if(source){
        for(const match of text.matchAll(/^(#{1,6}) +(.+)/gm))
            add(match[2],()=>{
                const area=main.querySelector("textarea");
                area.focus();area.setSelectionRange(match.index,match.index);
                const ratio=match.index/Math.max(1,text.length);
                window.scrollBy(0,area.getBoundingClientRect().top+ratio*area.scrollHeight);
            },match[1].length);
    }else for(const el of main.querySelectorAll("h1,h2,h3,h4,h5,h6"))
        add(el.textContent,()=>el.scrollIntoView(),Number(el.tagName[1]));
    outline.showModal();
};
ui("keys").onclick=()=>{
    outline.replaceChildren();
    const close=document.createElement("button");
    close.textContent=tr("Close","关闭")+" · Esc";
    close.onclick=()=>outline.close();
    outline.append(close);
    const rows=[[tr("Key","按键"),tr("Action","操作")],["t",tr("Contents","目录")],
        ["s",tr("Source / mixed","源码 / 混合")],["Ctrl+S",tr("Save","保存")],
        ["Ctrl+Z / Y",tr("Undo / redo","撤销 / 重做")],["+ / −",tr("Text size","字号")],
        ["?",tr("Shortcuts","快捷键帮助")],["Esc",tr("Close","关闭")]];
    if(active?.plain)rows.splice(1,2,["Ctrl+F",tr("Find","查找")],["Ctrl+G",tr("Go to line","跳转行号")]);
    for(const cells of rows){
        const row=document.createElement("div");row.className="keyrow";
        for(const value of cells){
            const cell=document.createElement("span");cell.textContent=value;row.append(cell);
        }
        outline.append(row);
    }
    outline.showModal();
};
window.addEventListener("keydown",event=>{
    if(event.isComposing || event.target.closest?.("textarea,input") || ui("grid").open)return;
    if(event.ctrlKey||event.metaKey||event.altKey||event.repeat||toggle.disabled)return;
    if(outline.open){
        if(event.key==="?")outline.close();
        return;
    }
    if(preview&&event.key.toLowerCase()==="i"&&!saving){
        event.preventDefault();
        wasm._md_checkpoint(session);
        active.temporary={scroll:scrollY,text};
        switchMode("mixed");
        editRange(...(active.editSelection??[0,0]));
        return;
    }
    const id=new Map([["t","toc"],["s","source"],["+","more"],["-","less"],["?","keys"]]).get(event.key);
    if(id){event.preventDefault();ui(id).click()}
});
const footer=document.querySelector("footer");
new ResizeObserver(()=>document.body.style.paddingBottom=(footer.offsetHeight+24)+"px").observe(footer);
const markdownName=name=>/\.(md|markdown|mdown|mkd|mkdn|mkdown)$/i.test(name);
function display() {
    if(active.plain){source=true;preview=false}
    document.querySelector("footer").hidden=false;
    const ticket=++revision;
    ranges=[];
    main.dataset.view=source?"source":preview?"preview":"live";
    for (const url of urls) URL.revokeObjectURL(url);
    urls.clear();
    toggle.disabled=false; toggle.textContent=source?tr("Preview","预览"):tr("Source","源码");
    if (source) {
        const pre=document.createElement("pre");pre.id="plain";
        main.replaceChildren(pre);styleReading();
        const editor=activate(pre,0,text.length);
        if(active.plain)editor.focus({preventScroll:true});
        return;
    }
    const tree=document.createDocumentFragment();
    const skip=wasm._md_metadata_end(session);
    const begin=wasm._md_text(session);
    const header=decoder.decode(wasm.HEAPU8.subarray(begin,begin+skip));
    if(header){
        const panel=document.createElement("section");
        panel.className="frontmatter";
        const label=document.createElement("strong"),fields=document.createElement("pre");
        label.textContent="Frontmatter · "+(header.startsWith("---")?"YAML":"TOML");
        const lines=header.trimEnd().split("\n").slice(1,-1);
        for(const line of lines){
            const key=/^(\s*[\w.\-\u0080-\uffff]+\s*[:=])/.exec(line)?.[0]??"";
            const span=document.createElement("b");
            span.textContent=key;
            fields.append(span,line.slice(key.length),"\n");
        }
        panel.append(label,fields);tree.append(panel);
        ranges.push({node:panel,start:0,end:header.trimEnd().length});
    }
    const body=text.slice(header.length);
    if(preview){
        const template=document.createElement("template");
        template.innerHTML=render(body);
        tree.append(template.content);
        if(!tree.children.length){
            const blank=document.createElement("p");
            blank.textContent=body||tr("Empty document","空文档");
            tree.append(blank);
        }
    }else buildLiveBlocks(tree,skip,header.length);
    const ids=new Set();
    for (const h of tree.querySelectorAll("h1,h2,h3,h4,h5,h6")) {
        const base=h.textContent.trim().toLowerCase().replace(/[^\p{L}\p{N} _-]/gu,"").replaceAll(" ","-");
        let slug=base, n=1;
        while(ids.has(slug)) slug=base+"-"+n++;
        ids.add(slug); h.id="md-"+slug;
    }
    for (const code of tree.querySelectorAll("pre code[class]")) highlight(code);
    for (const image of tree.querySelectorAll("img")) {
        const path=image.getAttribute("src");
        image.removeAttribute("src");
        local(path).then(({file})=>{
            if (ticket!==revision) return;
            const url=URL.createObjectURL(file); urls.add(url); image.src=url;
        }).catch(()=>{image.title=tr("Image unavailable","图片不可用");});
    }
    for(const wiki of tree.querySelectorAll("x-wikilink")){
        const target=wiki.dataset.target.trim();
        const [name,hash]=target.split("#",2);
        const a=document.createElement("a");
        const file=name&&!markdownName(name)?name+".md":name;
        a.setAttribute("href",file.split("/").map(encodeURIComponent).join("/")+(hash?"#"+hash:""));
        a.append(...wiki.childNodes);
        if(!a.textContent)a.textContent=target;
        wiki.replaceWith(a);
    }
    for (const a of tree.querySelectorAll("a[href]")) {
        const ref=a.getAttribute("href").trim();
        a.removeAttribute("href");
        if (/^https?:\/\//i.test(ref)) {
            a.href=ref; a.target="_blank"; a.rel="noopener noreferrer";
        } else if (!/^[a-z][\w+.-]*:/i.test(ref)) {
            const [path,fragment]=ref.split("#");
            const hash=fragment?"md-"+fragment:"";
            a.href="#"+hash;
            a.onclick=async event=>{
                event.preventDefault();
                try {
                    if (path) {
                        const next=await local(path);
                        if (ticket!==revision) return;
                        rememberLocation();
                        await openFile(next.handle,root,next.dir);
                    }
                    jump(hash);
                } catch(error) {status.textContent=error.message;}
            };
        }
    }
    main.replaceChildren(tree);styleReading();
    if (!preview){
        mountBlocks();
        if(!ranges.length)activate(main,0,text.length);
    }
    if(ui("rich").checked)renderExtras(ticket);
}
function decodeSession(bytes){
    const encoding=bytes[0]===255&&bytes[1]===254?"utf-16le":
        bytes[0]===254&&bytes[1]===255?"utf-16be":null;
    const utf8=encoding?encoder.encode(new TextDecoder(encoding,{fatal:true}).decode(bytes)):bytes;
    const next=withBytes(utf8,p=>wasm._md_open(p,utf8.length));
    if(!next)throw Error(tr("Expected UTF-8 or UTF-16 with BOM","需要 UTF-8 或带 BOM 的 UTF-16 文件"));
    return {next,encoding};
}
async function openFile(handle,parent=null,parts=[],untitled=false) {
    if (saving || composing)return;
    const request=++opening, prior=text;
    try {
        if(handle.isSameEntry){
            for(const tab of tabs){
                const other=tab===active?target:tab.target;
                if(other?.isSameEntry&&await handle.isSameEntry(other)){
                    if(request===opening)selectTab(tab);
                    return;
                }
            }
        }
        const file=handle.kind==="file"?await handle.getFile():handle;
        const bytes=new Uint8Array(await file.arrayBuffer());
        if(bytes.length!==file.size)throw Error(tr("Incomplete read. Reopen the file.","文件读取不完整，请重新打开。"));
        const prefix=await draftPrefix(file.name,bytes);
        if(request!==opening || prior!==text || saving || composing)return;
        const {next,encoding}=decodeSession(bytes);
        stash();
        wasm._md_move_register(session,next);
        ui("query").value=ui("replacement").value="";
        ui("search").hidden=true;
        active={untitled,encoding,plain:!markdownName(file.name)};tabs.push(active);
        session=next; original=bytes; target=handle; saved=text=current();
        draftKey=prefix+crypto.randomUUID();
        dir=parts; root=parent; source=active.plain;preview=false;
        ui("save").hidden=ui("mode").hidden=false;
        ui("copy").hidden=!!handle.createWritable;
        translate();refresh();
        document.querySelector("#file").textContent=file.name;
        status.textContent=!untitled&&!text.trim()?tr("Empty file","文档没有可显示的正文")+" · "+bytes.length+" B":"";
        restoreDraft(prefix);
        display();window.scrollTo(0,0);
    } catch(error) {status.textContent=error.message;}
}
toggle.onclick=()=>switchMode(source?"mixed":"source");
input.onchange=()=>{if(input.files.length) openFile(input.files[0]);};
document.querySelector("#open").onclick=async()=>{
    if(!window.showOpenFilePicker){input.value="";input.click();return}
    try { const [handle]=await showOpenFilePicker();await openFile(handle) }
    catch(error){if(error.name!=="AbortError")status.textContent=error.message}
};
if (window.opener) {
    function receive(event) {
        if (event.origin!==location.origin || event.source!==window.opener || event.data?.type!=="editor:open") return;
        window.removeEventListener("message",receive);
        window.opener=null;
        const channel=event.ports[0];
        if(channel)channel.onmessage=({data})=>{
            const sound=ui("sound");sound.replaceChildren();
            if(!data.name)return;
            for(const [i,name] of [data.name,data.paused?tr("Resume","继续"):tr("Pause","暂停"),tr("Stop","停止")].entries()){
                const b=document.createElement("button");b.textContent=name;b.onclick=()=>channel.postMessage(i);sound.append(b);
            }
        };
        openFile(event.data.file,event.data.parent);
    }
    window.addEventListener("message",receive);
    window.opener.postMessage({type:"editor:ready"},location.origin);
}

const encoder=new TextEncoder(), decoder=new TextDecoder("utf-8",{ignoreBOM:true});
let session=0, target, original, saved="", saving=false, composing=false, preview=false, opening=0;
const dirty=()=>session && text!==saved;
const tabs=[];
let active=null;
function stash(){
    if(!active)return;
    persistDraft();
    const area=main.querySelector("textarea");
    const selection=area?[Number(area.dataset.start)+area.selectionStart,
                          Number(area.dataset.start)+area.selectionEnd]:null;
    Object.assign(active,{target,original,saved,text,session,root,dir,source,preview,draftKey,
        query:ui("query").value,replacement:ui("replacement").value,
        scroll:scrollY,selection,copy:!ui("copy").hidden,message:status.textContent});
}
function selectTab(tab){
    if(saving||composing||tab===active)return;
    ++opening;
    stash();
    wasm._md_move_register(session,tab.session);
    active=tab;
    ui("query").value=tab.query??"";
    ui("replacement").value=tab.replacement??"";
    ui("search").hidden=true;
    ({target,original,saved,text,session,root,dir,source,preview,draftKey}=tab);
    ui("file").textContent=target.name;
    ui("copy").hidden=!tab.copy;
    status.textContent=tab.message;
    display();refresh();
    if(tab.selection){
        const [a,b]=tab.selection;
        if(source)main.querySelector("textarea").setSelectionRange(a,b);
        else editRange(a,b);
    }
    window.scrollTo(0,tab.scroll);
    rememberTabs();
}
function showTabs(){
    ui("tabs").replaceChildren();
    for(const tab of tabs){
        const here=tab===active;
        const button=document.createElement("button");
        button.textContent=((here?dirty():tab.text!==tab.saved)?"* ":"")+(here?target:tab.target).name;
        button.setAttribute("aria-current",String(here));
        button.onclick=()=>selectTab(tab);
        ui("tabs").append(button);
    }
    const close=document.createElement("button");
    close.textContent="×";close.title=tr("Close tab","关闭标签");
    close.onclick=()=>closeTab(false);
    ui("tabs").append(close);
}
function closeTab(force){
        if(saving||composing||!force&&dirty()&&!confirm(tr("Close with unsaved changes? ","关闭未保存的标签？ ")+target.name))return;
        ++opening;
        persistDraft();
        const index=tabs.indexOf(active);
        tabs.splice(index,1);
        const next=tabs[Math.min(index,tabs.length-1)];
        if(next)wasm._md_move_register(session,next.session);
        wasm._md_close(session);active=null;session=0;
        if(next){selectTab(next);return}
        ++revision;for(const url of urls)URL.revokeObjectURL(url);urls.clear();
        main.replaceChildren();ui("tabs").replaceChildren();status.textContent="";
        ui("file").textContent=document.title="editor";
        footer.hidden=ui("search").hidden=ui("save").hidden=ui("mode").hidden=ui("copy").hidden=ui("vim").hidden=true;
        ui("discard").hidden=toggle.disabled=true;target=root=null;text=saved=draftKey="";original=null;ranges=[];
        rememberTabs();
}
// Separate records per window. Only offer a draft against its exact base.
let draftKey="",draftTimer;
async function draftPrefix(name,bytes){
    const hash=new Uint8Array(await crypto.subtle.digest("SHA-256",bytes));
    return "www-markdown.draft.v1:"+encodeURIComponent(name)+":"+Array.from(hash,n=>n.toString(16).padStart(2,"0")).join("")+":";
}
function persistDraft(){
    clearTimeout(draftTimer);
    if(!draftKey)return;
    try{
        if(dirty())localStorage.setItem(draftKey,JSON.stringify({time:Date.now(),text}));
        else localStorage.removeItem(draftKey);
    }catch{status.textContent=tr("Draft storage unavailable","无法保存恢复草稿")}
}
function restoreDraft(prefix){
    try{
        const candidates=Object.keys(localStorage).filter(k=>k.startsWith(prefix))
            .map(k=>JSON.parse(localStorage.getItem(k))).sort((a,b)=>b.time-a.time);
        const draft=candidates.find(item=>typeof item.text==="string"&&item.text!==text);
        if(draft&&confirm(tr("Restore draft for ","恢复草稿？ ")+target.name+" · "+new Date(draft.time).toLocaleString()))
            replace(0,text.length,draft.text);
    }catch{status.textContent=tr("Draft unavailable","草稿不可用")}
}
window.addEventListener("pagehide",persistDraft);
document.addEventListener("visibilitychange",()=>{if(document.hidden)persistDraft()});
function withBytes(bytes,action){
    const p=wasm._malloc(bytes.length+1);
    if(!p)throw Error(tr("Out of memory","内存不足"));
    try{
        wasm.HEAPU8.set(bytes,p);
        wasm.HEAPU8[p+bytes.length]=0;
        return action(p);
    }finally{wasm._free(p)}
}
function current(){
    const p=wasm._md_text(session);
    return decoder.decode(wasm.HEAPU8.subarray(p,p+wasm._md_length(session)));
}
function refresh(){
    rememberTabs();
    showTabs();
    ui("discard").hidden=!active.temporary;
    ui("discard").disabled=saving;
    ui("discard").textContent=tr("Discard temporary edits","撤销临时编辑");
    for(const id of ["mode","source","toc","view"])ui(id).hidden=active.plain;
    ui("vim").hidden=!source;
    ui("vim").textContent=active.vim?["Normal","Insert","Visual","Lines"][wasm._md_vim_mode(session)]:"Vim";
    ui("mode").textContent=preview?tr("Live Preview","实时编辑"):tr("Preview","只读预览");
    ui("view").textContent=source?tr("Source","源码"):preview?tr("Read only","只读预览"):tr("Live Preview","实时编辑");
    ui("save").disabled=saving||(!dirty()&&!active.untitled);
    document.title=(dirty()?"* ":"")+target.name+" · editor";
    clearTimeout(draftTimer);
    draftTimer=setTimeout(persistDraft,300);
}
function switchMode(mode){
    if(active?.plain)return;
    if(!session)return;
    if(composing){main.querySelector("textarea")?.blur();if(composing)return}
    if(mode==="preview")ui("search").hidden=true;
    if(mode==="preview"&&active.temporary)finishTemporary(false);
    const selection=locationState().selection;
    preview=mode==="preview";
    source=mode==="source";
    keepPosition(display);
    if(source&&selection)main.querySelector("textarea").setSelectionRange(...selection);
    refresh();
}
ui("mode").onclick=()=>{
    const edit=preview;
    if(!preview)active.editSelection=!source&&main.querySelector("p textarea,h1 textarea,h2 textarea,h3 textarea,h4 textarea,h5 textarea,h6 textarea")?
        locationState().selection:null;
    switchMode(edit?"mixed":"preview");
    if(edit&&active.editSelection&&!preview&&ranges.some(r=>active.editSelection[0]>=r.start&&active.editSelection[1]<=r.end)){
        editRange(...active.editSelection);
        active.editSelection=null;
    }
};
ui("view").onclick=()=>switchMode(preview||source?"mixed":"preview");
function finishTemporary(discard){
    if(wasm._md_return(session,discard))return;
    const {scroll}=active.temporary;
    active.temporary=null;
    if(discard){
        text=current();
        switchMode("preview");
        window.scrollTo(0,scroll);
    }
}
ui("discard").onclick=()=>{if(!composing&&!saving)finishTemporary(true)};
const byteAt=i=>encoder.encode(text.slice(0,i)).length;
function replace(start,end,value){
    if(value.includes("\0")||wasm._md_select(session,byteAt(start),byteAt(end))||
       withBytes(encoder.encode(value),p=>wasm._md_insert(session,p,performance.now())))
        throw Error(tr("Change rejected","修改未生效"));
    text=current();
    refresh();
}
// Keep selection, undo and composition in the native textarea. The mirror
// contains only text nodes and spans, including when editing HTML files.
function highlightText(host,area){
    const layer=document.createElement("div");
    layer.className="tokens";
    layer.setAttribute("aria-hidden","true");
    host.prepend(layer);
    const config=/\.(toml|ini|conf|cfg|properties|yaml|yml|env|editorconfig|cnf|service|hcl)(\.|$)/i.test(target.name);
    const sql=/\.sql$/i.test(target.name);
    const markup=/\.(xml|html?|xhtml|vue|svelte|xsl|xsd|rss|atom)$/i.test(target.name);
    const pattern=/("(?:\\.|[^"\\\n])*"|'[^'\n]*')|(#[^\n]*|\/\/[^\n]*|^;[^\n]*|--[ \t][^\n]*|<!--.*?-->)|(^[ \t]*\[[^\n]*\]|(?<![\w.-])[\w.-]+(?=[ \t]*[:=])|<\/?[\w:-]+)|(\b(?:true|false|null|none|let|const|fn|def|return|if|else|for|while|import|function|export|var|class|struct|enum|public|private|static|void|int|bool|string|new|async|await|from|in|do|done|then|fi|run|copy|cmd|workdir|package|use|select|insert|update|delete|into|where|join|order|by|as|create|table|values|\d+(?:\.\d+)?)\b)/gim;
    function paint(){
        const value=area.value;
        const color=value.length<=256000&&!/\.(txt|log)$/i.test(target.name);
        host.classList.toggle("colored",color);
        layer.hidden=!color;
        if(!color)return;
        const fragment=document.createDocumentFragment();
        let pos=0;
        for(const m of value.matchAll(pattern)){
            const span=document.createElement("span");
            if(m[0].startsWith("--")&&!sql&&!/\.lua$/i.test(target.name))continue;
            span.className=m[1]?"literal":m[2]?"comment":m[3]&&(config||markup)?"field":"constant";
            span.textContent=m[0];
            fragment.append(value.slice(pos,m.index),span);
            pos=m.index+m[0].length;
        }
        fragment.append(value.slice(pos));
        layer.replaceChildren(fragment);
    }
    area.addEventListener("input",paint);
    area.addEventListener("scroll",()=>{layer.scrollLeft=area.scrollLeft;layer.scrollTop=area.scrollTop});
    paint();
}
function activate(host,start,end){
    const area=document.createElement("textarea");
    area.dataset.start=start;
    area.setAttribute("aria-label",active.plain?tr("Text","文本"):tr("Markdown source","Markdown 源码"));
    area.value=text.slice(start,end);
    if(!text.length)area.placeholder=tr("Empty document · type to begin","空文档，可直接输入");
    area.readOnly=source&&active.vim&&wasm._md_vim_mode(session)!==1;
    area.spellcheck=false;
    host.replaceChildren(area);
    if(source&&active.numbers){
        const gutter=document.createElement("div");
        gutter.className="numbers";gutter.setAttribute("aria-hidden","true");
        host.classList.add("numbered");host.prepend(gutter);
        const update=()=>{
            const count=area.value.split("\n").length;
            if(count===Number(gutter.dataset.lines))return;
            gutter.dataset.lines=count;
            gutter.textContent=Array.from({length:count},(_,i)=>i+1).join("\n");
            host.style.setProperty("--gutter",(String(count).length+2)+"ch");
        };
        area.addEventListener("input",update);update();
    }
    if(active.plain)highlightText(host,area);
    function fit(){area.style.height="auto";area.style.height=area.scrollHeight+6+"px"}
    fit();
    function sync(){
        const before=text.slice(start,end), after=area.value;
        if(before===after)return;
        let i=0,j=before.length,k=after.length;
        while(i<j&&before[i]===after[i])i++;
        if(i && /[\uD800-\uDBFF]/.test(before[i-1]))i--;
        while(j>i&&k>i&&before[j-1]===after[k-1]){j--;k--}
        if(j<before.length&&/[\uDC00-\uDFFF]/.test(before[j])){j++;k++}
        try{
            replace(start+i,start+j,after.slice(i,k));
            const delta=after.length-before.length;
            for(const range of ranges){
                if(range.node===host)range.end+=delta;
                else if(range.start>=end){range.start+=delta;range.end+=delta}
            }
            end=start+after.length;
            fit();
            status.textContent="";
        }catch(error){area.value=before;if(active.plain)display();status.textContent=error.message}
    }
    area.oncompositionstart=()=>{composing=true};
    area.oncompositionend=()=>{composing=false;sync()};
    area.oninput=()=>{if(!composing)sync()};
    area.onkeydown=e=>{
        if(!source&&!composing&&!e.isComposing&&!e.altKey&&!e.metaKey&&!e.ctrlKey){
            if(e.key==="Escape"){
                e.preventDefault();switchMode("preview");return;
            }
            if(!e.shiftKey&&area.selectionStart===area.selectionEnd){
                const pos=area.selectionStart;
                const prev=["ArrowLeft","ArrowUp"].includes(e.key)&&pos===0;
                const next=["ArrowRight","ArrowDown"].includes(e.key)&&pos===area.value.length;
                if(prev||next){
                    const adjacent=next?ranges.find(r=>r.start>end):ranges.filter(r=>r.end<start).pop();
                    if(adjacent){
                        e.preventDefault();
                        const to=next?adjacent.start:adjacent.end;
                        display();editRange(to,to);
                        return;
                    }
                }
            }
        }
        if(!source&&!composing&&e.shiftKey&&["ArrowDown","ArrowUp"].includes(e.key)){
            const down=e.key==="ArrowDown";
            const adjacent=down?ranges.find(r=>r.start>end):ranges.filter(r=>r.end<start).pop();
            if(adjacent&&(down?area.selectionEnd===area.value.length:area.selectionStart===0)){
                e.preventDefault();
                const a=down?start+area.selectionStart:adjacent.start;
                const b=down?adjacent.end:start+area.selectionEnd;
                display();editRange(a,b);
                return;
            }
        }
        if(!active.plain&&!composing&&e.ctrlKey&&e.code==="Space"&&root){
            const prefix=/\[\[([^\]\n]*)$/.exec(area.value.slice(0,area.selectionStart));
            if(prefix){
                e.preventDefault();
                browseNotes({area,start:area.selectionStart-prefix[1].length,end:area.selectionEnd,query:prefix[1]});
                return;
            }
        }
        if(source&&active.vim&&!composing&&!e.isComposing&&handleVim(e,area))return;
        if(composing||e.key!=="Tab")return;
        e.preventDefault();
        if(!wasm._md_select(session,byteAt(start+area.selectionStart),byteAt(start+area.selectionEnd)) &&
           !wasm._md_indent(session,e.shiftKey,performance.now()))reselect();
    };
    area.onbeforeinput=e=>{
        if(e.inputType==="historyUndo"||e.inputType==="historyRedo"){
            e.preventDefault();historyStep(e.inputType==="historyRedo");
        }
    };
    return area;
}
function reselect(){
    text=current();refresh();
    const p=wasm._md_text(session);
    const offset=n=>decoder.decode(wasm.HEAPU8.subarray(p,p+n)).length;
    const a=offset(wasm._md_anchor(session)),b=offset(wasm._md_caret(session));
    display();
    if(!source)editRange(Math.min(a,b),Math.max(a,b));
    else{
        const area=main.querySelector("textarea");
        area.focus();area.setSelectionRange(Math.min(a,b),Math.max(a,b));
    }
}
function historyStep(redo){
    if(!composing&&!wasm._md_history(session,redo))reselect();
}
let ranges=[];
function editRange(a,b){
    let block=ranges.find(r=>a>=r.start&&b<=r.end);
    if(!block&&a<b){
        const first=ranges.findIndex(r=>a>=r.start&&a<=r.end);
        const last=ranges.findIndex(r=>b>=r.start&&b<=r.end);
        if(first>=0&&last>first){
            block=ranges[first];
            block.end=ranges[last].end;
            for(const item of ranges.splice(first+1,last-first))item.node.remove();
        }
    }
    if(!block&&ranges.length)block=ranges.find(r=>r.start>=a)??ranges.at(-1);
    const start=block?.start??0;
    const host=block?.node??main;
    const area=activate(host,start,block?.end??text.length);
    area.focus({preventScroll:true});
    area.setSelectionRange(Math.max(0,a-start),Math.max(0,b-start));
    const rect=area.getBoundingClientRect();
    if(rect.bottom<60||rect.top>innerHeight-footer.offsetHeight)area.scrollIntoView({block:"center"});
}
function buildLiveBlocks(tree,start,offset){
    // Bind each source interval to its own rendered fragment. A definition
    // may produce no element, and a compound block may produce several.
    const count=wasm._md_scan(session),p=wasm._md_text(session);
    const template=document.createElement("template");
    const blocks=[];
    const definitions=[];
    for(let i=0;i<count;i++){
        const end=wasm._md_block_end(session,i);
        const raw=decoder.decode(wasm.HEAPU8.subarray(p+start,p+end));
        blocks.push(raw);
        start=end;
        // Only share definition blocks that the Markdown parser consumes in full.
        if(/^ {0,3}\[[^\]\n]+\]:/.test(raw)&&!render(raw).trim())definitions.push(raw);
    }
    const references=definitions.length?"\n\n"+definitions.join("\n"):"";
    for(const raw of blocks){
        if(raw.trim()){
            const value=raw.replace(/\n+$/,"");
            template.innerHTML=render(raw.includes("[")?raw+references:raw);
            const content=template.content;
            let node=content.firstElementChild;
            if(!node||content.children.length!==1||node.matches("hr")){
                node=document.createElement("section");
                if(content.children.length)node.append(content);
                else node.textContent=value;
            }
            tree.append(node);
            ranges.push({node,start:offset,end:offset+value.length});
        }
        offset+=raw.length;
    }
}
function mountBlocks(){
    for(const range of ranges){
        const {node,start,end}=range;
        if(!node.matches("ul,ol"))continue;
        const tasks=[...text.slice(start,end).matchAll(/^[ \t]*(?:[-+*]|\d+[.)])\s+\[([ xX])\]/gm)];
        const boxes=node.querySelectorAll("input[type=checkbox]");
        if(tasks.length!==boxes.length)continue;
        boxes.forEach((box,i)=>{
            box.disabled=false;
            box.onchange=()=>{
                const line=ranges.find(r=>r.node.contains(box));
                if(!line)return;
                const at=line.start+(line===range?tasks[i].index:0)+tasks[i][0].length-2;
                if(!/^\[[ xX]\]$/.test(text.slice(at-1,at+2))){display();return}
                replace(at,at+1,box.checked?"x":" ");
                display();
            };
        });
    }
    // A simple list expands only the current item. Keep nested and multiline
    // lists together when their source lines don't map one-to-one.
    ranges=ranges.flatMap(range=>{
        if(!range.node.matches("ul,ol"))return [range];
        const items=[...range.node.children];
        const lines=text.slice(range.start,range.end).split("\n");
        if(lines.length!==items.length||!lines.every(line=>/^\s*(?:[-+*]|\d+[.)])\s/.test(line)))return [range];
        let at=range.start;
        return items.map((node,i)=>{
            const start=at,end=start+lines[i].length;
            at=end+1;
            return {node,start,end};
        });
    });
}
function clickOffset(event,block){
    const caret=document.caretPositionFromPoint?.(event.clientX,event.clientY);
    if(!event.detail||!caret||caret.offsetNode.nodeType!==Node.TEXT_NODE||
       !block.node.contains(caret.offsetNode))return block.end;
    const raw=text.slice(block.start,block.end);
    const walker=document.createTreeWalker(block.node,NodeFilter.SHOW_TEXT);
    let cursor=0;
    while(walker.nextNode()){
        const node=walker.currentNode;
        const pos=raw.indexOf(node.data,cursor);
        if(pos<0)continue;
        if(node===caret.offsetNode)return block.start+pos+caret.offset;
        cursor=pos+node.length;
    }
    return block.end;
}
main.addEventListener("click",event=>{
    if(source||preview||composing||event.target.closest("textarea,a,button,input")||!getSelection().isCollapsed)return;
    const block=ranges.find(r=>r.node.contains(event.target));
    if(!block)return;
    if(block?.node.matches("table")&&openGrid(block))return;
    const pos=clickOffset(event,block);
    if(main.querySelector("textarea"))display();
    editRange(pos,pos);
});
window.addEventListener("keydown",e=>{
    if(composing||e.isComposing||document.querySelector("dialog[open]")||!(e.ctrlKey||e.metaKey)||e.altKey)return;
    const key=e.key.toLowerCase();
    if(key==="n"||key==="p"||key==="o"){
        e.preventDefault();ui(key==="n"?"create":key==="o"||ui("folder").hidden?"open":"folder").click();return;
    }
    if(!session)return;
    if(active.plain&&key==="g"){e.preventDefault();ui("line").click();return}
    if(!active.plain&&["1","2","3"].includes(key)){e.preventDefault();switchMode(["","mixed","source","preview"][key]);return}
    if(key==="f"&&!preview){e.preventDefault();ui("search").hidden=false;ui("query").select();ui("query").focus()}
    else if(key==="s"){e.preventDefault();saveFile(e.shiftKey)}
    else if(e.target.closest?.("#search"))return;
    else if(!preview&&(key==="z"||key==="y")){
        e.preventDefault();historyStep(key==="y"||e.shiftKey);
    }
});
window.addEventListener("beforeunload",e=>{
    if(dirty()||saving||tabs.some(t=>t!==active&&t.saved!==t.text)){e.preventDefault();e.returnValue=""}
});
function encoded(){
    const p=wasm._md_encode(session);
    if(!p)throw Error(tr("Encoding failed","编码失败"));
    let bytes=wasm.HEAPU8.slice(p,p+wasm._md_size(session));
    // Preserve mixed LF/CRLF files for edits that keep the line count.
    const base=new TextDecoder(active.encoding||"utf-8").decode(original);
    if(base.includes("\r\n")&&/(^|[^\r])\n/.test(base)){
        const endings=base.match(/\r?\n/g);
        const content=decoder.decode(bytes);
        let i=0;
        const restored=content.replace(/\r?\n/g,e=>endings[i++]??e);
        if(i===endings.length)bytes=encoder.encode(restored);
    }
    if(!active.encoding)return bytes;
    const value=decoder.decode(bytes);
    const view=new DataView(new ArrayBuffer(2+2*value.length));
    const little=active.encoding==="utf-16le";
    view.setUint16(0,0xfeff,little);
    for(let i=0;i<value.length;i++)view.setUint16(2+i*2,value.charCodeAt(i),little);
    return new Uint8Array(view.buffer);
}
function download(){
    if(composing)return;
    const a=document.createElement("a");
    a.href=URL.createObjectURL(new Blob([encoded()],{type:active.plain?"text/plain":"text/markdown"}));
    a.download=target.name;
    a.click();
    setTimeout(()=>URL.revokeObjectURL(a.href),60000);
    status.textContent=tr("Copy requested. Original unchanged.","已请求下载副本，原文件未更新。");
}
const equal=(a,b)=>a.length===b.length&&a.every((v,i)=>v===b[i]);
let checking=false;
async function checkDisk(){
    if(checking||!target?.getFile||saving||composing||active.temporary||ui("grid").open)return;
    const file=target,base=original,tab=active,request=opening;
    const stale=()=>active!==tab||file!==target||base!==original||request!==opening||
        saving||composing||tab.temporary||ui("grid").open;
    checking=true;
    try{
        const version=await file.getFile();
        if(stale()||tab.lastVersion===version.lastModified&&base.length===version.size)return;
        const bytes=new Uint8Array(await version.arrayBuffer());
        if(stale()||bytes.length!==version.size)return;
        if(equal(base,bytes)){tab.lastVersion=version.lastModified;return}
        const prefix=await draftPrefix(file.name,bytes);
        if(stale())return;
        if(dirty()){status.textContent=tr("File changed on disk","原文件已被修改");return}
        const state=locationState();
        const {next,encoding}=decodeSession(bytes);
        wasm._md_move_register(session,next);
        wasm._md_close(session);
        tab.encoding=encoding;tab.lastVersion=version.lastModified;
        session=next;original=bytes;saved=text=current();
        draftKey=prefix+crypto.randomUUID();
        restoreView(state);
        status.textContent=tr("Reloaded from disk","已重新读取文件");
    }catch(error){if(!stale())status.textContent=error.message}
    finally{checking=false}
}
window.addEventListener("focus",checkDisk);
setInterval(()=>{if(!document.hidden)checkDisk()},3000);
async function saveFile(as=false,named=null){
    if(!session||saving||composing)return;
    as=as||active.untitled;
    if(!as&&!dirty())return true;
    if(!named&&(as?!window.showSaveFilePicker:!target.createWritable)){download();return}
    saving=true;refresh();
    const snapshot=text;
    let stream;
    try{
        const data=encoded();
        const output=named??(as?await showSaveFilePicker({suggestedName:target.name,
            types:active.plain?[]:[{description:"Markdown",accept:{"text/markdown":[".md",".markdown",".mdown"]}}]}):target);
        if(as)for(const tab of tabs){
            if(tab!==active&&tab.target.kind==="file"&&await output.isSameEntry(tab.target))
                throw Error(tr("Already open in another tab","目标文件已在其他标签中打开"));
        }
        if(output.requestPermission && await output.requestPermission({mode:"readwrite"})!=="granted")
            throw Error(tr("Write access denied","未获得写入权限"));
        const read=async()=>new Uint8Array(await (await output.getFile()).arrayBuffer());
        const different=as&&(target.kind!=="file"||!await output.isSameEntry(target));
        const baseline=different?await read():original;
        if(named&&baseline.length)throw Error(tr("File exists","文件已存在"));
        stream=await output.createWritable({mode:"exclusive"});
        if(!equal(await read(),baseline))throw Error(tr("File changed on disk","原文件已被修改"));
        await stream.write(data);
        await stream.close();stream=null;
        if(!equal(await read(),data))throw Error(tr("Could not verify save","无法验证写入结果"));
        if(different){
            target=output;
            if(!named){root=null;dir=[]}
            ui("file").textContent=target.name;
            const plain=!markdownName(target.name);
            if(plain!==active.plain){
                active.plain=source=plain;preview=false;
                display();
            }
        }
        active.untitled=false;ui("copy").hidden=true;
        const prefix=await draftPrefix(target.name,data);
        const previous=draftKey;
        saved=snapshot;original=data;draftKey=prefix+crypto.randomUUID();
        active.lastVersion=null;
        if(active.temporary)finishTemporary(false);
        status.textContent=tr("Saved","已保存");
        persistDraft();
        try{localStorage.removeItem(previous)}catch{}
        return true;
    }catch(error){
        if(stream)await stream.abort().catch(()=>{});
        if(error.name==="AbortError")return;
        ui("copy").hidden=false;
        status.textContent=error.message+tr(" · Download a copy"," · 可下载副本");
    }finally{saving=false;refresh()}
}
ui("save").onclick=()=>saveFile();
ui("saveAs").onclick=()=>saveFile(true);
let nextUntitled=0;
ui("create").onclick=async()=>{
    if(saving||composing)return;
    const ext=active?.plain?target.name.match(/\.[^.]+$/)?.[0]||".txt":".md";
    await openFile(new File([],"Untitled-"+(++nextUntitled)+ext),null,[],true);
    if(active?.untitled)main.querySelector("textarea")?.focus();
};
let pageClip="";
ui("clipCopy").onclick=async()=>{
    if(!session)return;
    const area=main.querySelector("textarea");
    pageClip=area?area.value.slice(area.selectionStart,area.selectionEnd):getSelection().toString();
    if(!pageClip)pageClip=text;
    try{await navigator.clipboard.writeText(pageClip)}
    catch{status.textContent=tr("Copied within this page","已复制到页内剪贴板")}
};
ui("clipPaste").onclick=async()=>{
    if(!session||preview||composing)return;
    const tab=active,prior=text;
    let value;
    try{value=await navigator.clipboard.readText()}catch{value=pageClip}
    if(!value||tab!==active||prior!==text||composing)return;
    if(!main.querySelector("textarea"))switchMode("source");
    const area=main.querySelector("textarea");
    if(area.readOnly)return;
    area.setRangeText(value,area.selectionStart,area.selectionEnd,"end");
    area.dispatchEvent(new Event("input"));area.focus();
};
ui("copy").onclick=download;

function findText(back,substitute=false){
    const query=ui("query").value;
    if(!query||!session||preview||composing)return;
    if(!source)switchMode("source");
    const area=main.querySelector("textarea");
    const a=area.selectionStart,b=area.selectionEnd;
    if(substitute&&text.slice(a,b)===query){
        replace(a,b,ui("replacement").value);
        reselect();return;
    }
    let pos=back?(a?text.lastIndexOf(query,a-1):-1):text.indexOf(query,b);
    if(pos<0)pos=back?text.lastIndexOf(query):text.indexOf(query);
    if(pos<0){status.textContent=tr("Not found","未找到");return}
    status.textContent="";
    area.focus();
    area.setSelectionRange(pos,pos+query.length);
    window.scrollBy(0,area.getBoundingClientRect().top+area.scrollHeight*pos/text.length-innerHeight/3);
}
ui("search").onsubmit=e=>{e.preventDefault();findText(false)};
ui("back").onclick=()=>findText(true);
ui("replace").onclick=()=>findText(false,true);
ui("dismiss").onclick=()=>{ui("search").hidden=true};
ui("search").onkeydown=e=>{
    if(e.key==="Escape"&&!e.isComposing){
        e.preventDefault();ui("dismiss").click();main.querySelector("textarea")?.focus();
    }
};

ui("vim").onclick=()=>{
    const area=main.querySelector("textarea");
    if(!area||composing)return;
    wasm._md_select(session,byteAt(area.selectionStart),byteAt(area.selectionStart));
    wasm._md_vim_key(session,27,performance.now());
    active.vim=!active.vim;
    reselect();
};
function handleVim(e,area){
    const mode=wasm._md_vim_mode(session);
    if(e.altKey||e.metaKey||mode===1&&e.key!=="Escape")return false;
    const keys={Escape:27,Enter:13,ArrowLeft:104,ArrowRight:108,ArrowUp:107,ArrowDown:106};
    if(e.ctrlKey&&["o","i"].includes(e.key)){
        e.preventDefault();e.stopPropagation();goHistory(e.key==="i");return true;
    }
    const key=e.ctrlKey?(e.key==="r"?18:0):keys[e.key]??(e.key.length===1?e.key.charCodeAt(0):0);
    if(!key||key>127)return false;
    e.preventDefault();e.stopPropagation();
    if(mode<=1)wasm._md_select(session,byteAt(area.selectionStart),byteAt(area.selectionEnd));
    const result=wasm._md_vim_key(session,key,performance.now());
    reselect();
    // VimResult in core/vim.h.
    if(result===6){ui("search").hidden=false;ui("query").focus()}
    if(result===7||result===8)findText(result===8);
    if(result===9)runCommand(prompt(":")?.trim());
    if(result===10)openAtCaret();
    return true;
}

// Preserve irregular tables and escaped pipes by leaving them in source mode.
function openGrid(block){
    const raw=text.slice(block.start,block.end);
    if(raw.includes("\\|")||raw.includes("\x60"))return false;
    const rows=raw.split("\n").map(line=>line.trim().replace(/^\||\|$/g,"").split("|").map(cell=>cell.trim()));
    if(rows.length<2||rows.some(row=>row.length!==rows[0].length)||
       !rows[1].every(cell=>/^:?-+:?$/.test(cell)))return false;
    const dialog=ui("grid");
    let col=0,row=0;
    function draw(){
        const table=document.createElement("table");
        dialog.replaceChildren(table);
        rows.forEach((cells,y)=>{
            if(y===1)return;
            const tr=table.insertRow();
            cells.forEach((cell,x)=>{
                const input=document.createElement("input");
                input.value=cell;
                input.onfocus=()=>{col=x;row=y};
                input.oninput=()=>{cells[x]=input.value};
                tr.insertCell().append(input);
            });
        });
        function action(label,fn){
            const button=document.createElement("button");
            button.textContent=label;button.onclick=fn;dialog.append(button);
        }
        action(tr("+ Row","+ 行"),()=>{rows.splice(Math.max(2,row+1),0,Array(rows[0].length).fill(""));draw()});
        action(tr("− Row","− 行"),()=>{if(row>1){rows.splice(row,1);row=0;draw()}});
        action(tr("+ Column","+ 列"),()=>{rows.forEach((r,y)=>r.splice(col+1,0,y===1?"---":""));draw()});
        action(tr("− Column","− 列"),()=>{if(rows[0].length>1){rows.forEach(r=>r.splice(col,1));col=0;draw()}});
        action(tr("Cancel","取消"),()=>dialog.close());
        action(tr("Apply","应用"),apply);
    }
    function apply(){
        const result=rows.map(r=>"| "+r.map(c=>c.replaceAll("|","\\|")).join(" | ")+" |").join("\n");
        if(result!==raw)replace(block.start,block.end,result);
        dialog.close();display();
    }
    dialog.onkeydown=e=>{if(e.key==="Enter"&&!e.isComposing&&e.target.matches("input")){e.preventDefault();apply()}};
    draw();dialog.showModal();return true;
}

const notes=ui("notes"),filter=ui("filter"),matches=ui("matches");
let scan=0;
ui("exitNotes").onclick=()=>notes.close();
notes.onclose=()=>{if(notes.open)return;
    ++scan;matches.replaceChildren();filter.oninput=null;
    ui("content").onclick=ui("incoming").onclick=ui("graph").onclick=null};
ui("folder").hidden=!window.showDirectoryPicker;
ui("folder").onclick=()=>browseNotes();
async function browseNotes(completion){
    const ticket=++scan;
    try{
        const base=root??await window.showDirectoryPicker({mode:"read"});
        if(ticket!==scan)return;
        const entries=[];
        matches.replaceChildren();
        let search=0;
        filter.value=completion?.query??"";
        ui("content").hidden=!!completion;
        ui("graph").hidden=ui("incoming").hidden=!!completion||!target;
        matches.className="";
        notes.showModal();filter.focus();
        function add(item,parent=matches){
            const button=document.createElement("button");
            button.textContent=item.path;
            button.onclick=()=>{
                notes.close();
                if(!completion){rememberLocation();openFile(item.handle,base,item.parts);return}
                const {area,start,end}=completion;
                if(!area.isConnected)return;
                const path="../".repeat(dir.length)+item.path.replace(/\.md$/i,"");
                const suffix=area.value.slice(end,end+2)==="]]"?"":"]]";
                area.setRangeText(path+suffix,start,end,"end");
                area.dispatchEvent(new Event("input"));area.focus();
            };
            parent.append(button);
        }
        function list(){
            search++;
            matches.replaceChildren();
            matches.className="";
            const query=filter.value.toLowerCase();
            for(const item of entries)if(item.path.toLowerCase().includes(query))add(item);
        }
        function destinations(item,body){
            const result=new Set();
            const clean=body.replace(/^```[^\n]*\n[\s\S]*?^```/gm,"");
            for(const link of clean.matchAll(/\[\[([^\]#|\n]+)|\]\(([^)#\n]+)/g)){
                let path=link[1]||link[2];
                try{if(!link[1])path=decodeURIComponent(path)}catch{continue}
                if(/^\/|^[a-z]+:/i.test(path))continue;
                const parts=item.parts.slice();
                let valid=true;
                for(const part of path.split("/")){
                    if(part===".."){if(!parts.length){valid=false;break}parts.pop()}
                    else if(part&&part!==".")parts.push(part);
                }
                if(!valid)continue;
                if(link[1]&&!markdownName(path))parts[parts.length-1]+=".md";
                const exact=entries.find(e=>e.path===parts.join("/"));
                if(exact)result.add(exact);
                else if(link[1]&&!path.includes("/")){
                    const options=entries.filter(e=>e.handle.name===parts.at(-1));
                    if(options.length===1)result.add(options[0]);
                }
            }
            return result;
        }
        async function find(backlinks,graph=false){
            const run=++search;
            matches.replaceChildren();
            matches.className=graph?"relations":"";
            const query=filter.value.toLowerCase();
            const current=entries.find(e=>e.path===[...dir,target?.name].join("/"));
            let incoming=matches;
            if(graph&&current){
                incoming=document.createElement("div");
                const label=document.createElement("strong"),out=document.createElement("div");
                label.textContent="→ "+current.path+" →";
                matches.append(incoming,label,out);
                for(const to of destinations(current,text))if(to!==current)add(to,out);
            }
            for(const item of entries){
                if(ticket!==scan||run!==search)return;
                try{
                    const body=await (await item.handle.getFile()).text();
                    if(ticket!==scan||run!==search)return;
                    if(backlinks){
                        if(item===current||!destinations(item,body).has(current))continue;
                    }else if(!body.toLowerCase().includes(query))continue;
                    add(item,incoming);
                }catch{if(ticket===scan)status.textContent=tr("Skipped unreadable note","跳过无法读取的笔记")}
            }
        }
        filter.oninput=list;
        ui("content").onclick=()=>find(false);
        ui("incoming").onclick=()=>find(true);
        ui("graph").onclick=()=>find(true,true);
        const pending=[{folder:base,parts:[]}];
        while(pending.length&&ticket===scan){
            const {folder,parts}=pending.pop();
            try{
                for await(const handle of folder.values()){
                    if(ticket!==scan)return;
                    if(handle.kind==="directory"){
                        if(!handle.name.startsWith(".")&&handle.name!=="$RECYCLE.BIN")
                            pending.push({folder:handle,parts:[...parts,handle.name]});
                    }else if(markdownName(handle.name)){
                        entries.push({handle,parts,path:[...parts,handle.name].join("/")});
                    }
                }
            }catch{if(ticket===scan)status.textContent=tr("Skipped unreadable folder","跳过无法读取的文件夹")}
        }
        if(ticket!==scan)return;
        entries.sort((a,b)=>a.path.localeCompare(b.path));
        list();
    }catch(error){if(error.name!=="AbortError")status.textContent=error.message}
}

const backward=[],forward=[];
function locationState(){
    const area=main.querySelector("textarea");
    const start=Number(area?.dataset.start||0);
    return {tab:active,scroll:scrollY,source,preview,
        selection:area?[start+area.selectionStart,start+area.selectionEnd]:null};
}
function rememberLocation(){
    if(!active)return;
    backward.push(locationState());
    if(backward.length>128)backward.shift();
    forward.length=0;
}
function goHistory(next){
    const from=next?forward:backward,to=next?backward:forward;
    if(composing||saving)return;
    while(from.length){
        const state=from.pop();
        if(!tabs.includes(state.tab))continue;
        if(active)to.push(locationState());
        selectTab(state.tab);
        restoreView(state);
        break;
    }
}
function restoreView(state){
    source=state.source;preview=state.preview;
    display();refresh();
    if(state.selection&&!preview){
        const [a,b]=state.selection.map(v=>Math.min(v,text.length));
        if(source){
            const area=main.querySelector("textarea");
            area.focus();area.setSelectionRange(a,b);
        }else editRange(a,b);
    }
    window.scrollTo(0,state.scroll);
}
function goLine(number){
    if(!session||!Number.isSafeInteger(number)||number<1)return;
    let offset=0;
    for(let i=1;i<number;i++){
        const pos=text.indexOf("\n",offset);
        if(pos<0){offset=text.length;break}
        offset=pos+1;
    }
    rememberLocation();
    switchMode("source");
    const area=main.querySelector("textarea");
    area.focus();area.setSelectionRange(offset,offset);
    window.scrollBy(0,area.getBoundingClientRect().top+area.scrollHeight*offset/Math.max(1,text.length)-innerHeight/3);
}
ui("line").onclick=()=>goLine(Number(prompt(tr("Line","行号"))));
ui("return").onclick=()=>goHistory(false);
async function openAtCaret(){
    const area=main.querySelector("textarea");
    if(!area)return;
    const pos=area.selectionStart;
    for(const m of text.matchAll(/\[\[([^\]|\n]+)(?:\|[^\]\n]*)?\]\]|\[[^\]\n]*\]\(([^)\n]+)\)/g)){
        if(pos<m.index||pos>m.index+m[0].length)continue;
        const [name,hash]=(m[1]||m[2]).split("#");
        if(name)await runCommand("e "+(m[1]&&!markdownName(name)?name+".md":name));
        if(hash){switchMode("mixed");jump("md-"+hash)}
        break;
    }
}
async function runCommand(cmd){
    if(!cmd||saving||composing||!session)return;
    if(/^\d+$/.test(cmd)){goLine(Number(cmd));return}
    const [,verb,arg]=/^(\S+)\s*(.*)$/.exec(cmd);
    const tab=active;
    try{
        if(verb==="set"&&arg==="novim"){ui("vim").click();return}
        if(verb==="set"&&/^(no)?nu(mber)?$/.test(arg)){
            active.numbers=!arg.startsWith("no");reselect();return;
        }
        if(verb==="new"){ui("create").click();return}
        if(verb==="bn"||verb==="bp"){
            selectTab(tabs[(tabs.indexOf(active)+(verb==="bn"?1:-1)+tabs.length)%tabs.length]);
            return;
        }
        if(verb==="qa"){
            if((dirty()||tabs.some(t=>t!==active&&t.text!==t.saved))&&
                !confirm(tr("Close all tabs with unsaved changes?","关闭全部标签并放弃未保存的更改？")))return;
            while(active)closeTab(true);
            return;
        }
        if(verb==="e"){
            if(!arg){ui("open").click();return}
            const next=await local(arg);
            if(tab!==active)return;
            rememberLocation();
            await openFile(next.handle,root,next.dir);return;
        }
        if(verb==="q"||verb==="q!"){
            if(verb==="q"&&(active.temporary?active.temporary.text!==text:dirty())){
                status.textContent=tr("Unsaved changes","有未保存的更改");return;
            }
            if(active.temporary)finishTemporary(true);
            else closeTab(verb==="q!");
            return;
        }
        if(!["w","wq","x"].includes(verb))throw Error(tr("Unknown command","未知命令"));
        const temporary=active.temporary;
        let output=null;
        if(arg){
            if(!root||/[\/\\\r\n]/.test(arg)||!markdownName(arg))
                throw Error(tr("Choose a Markdown name in this folder","请指定当前目录中的 Markdown 文件名"));
            let folder=root;
            for(const part of dir)folder=await folder.getDirectoryHandle(part);
            if(await folder.requestPermission({mode:"readwrite"})!=="granted")throw Error(tr("Permission denied","未授权"));
            try{await folder.getFileHandle(arg);throw Error(tr("File exists","文件已存在"))}
            catch(error){if(error.name!=="NotFoundError")throw error}
            if(active!==tab)return;
            output=await folder.getFileHandle(arg,{create:true});
            if(active!==tab)return;
        }
        if(await saveFile(!!output,output)&&verb!=="w"&&active===tab&&!dirty()){
            if(temporary)switchMode("preview");
            else closeTab(false);
        }
    }catch(error){status.textContent=error.message}
}

// Store handles and view state only. Document bodies stay in the files or drafts.
let database,restoreInProgress=false,tabsTimer;
function tabStore(){
    return database??=new Promise((resolve,reject)=>{
        const req=indexedDB.open("www-markdown.views",1);
        req.onupgradeneeded=()=>req.result.createObjectStore("sessions");
        req.onsuccess=()=>resolve(req.result);
        req.onerror=()=>reject(req.error);
    });
}
function rememberTabs(){
    clearTimeout(tabsTimer);
    if(!restoreInProgress)tabsTimer=setTimeout(writeTabs,350);
}
async function writeTabs(){
    if(restoreInProgress||!active)return;
    const views=[];
    for(const tab of tabs){
        const {scroll,selection,preview:reading,source:plain}=tab===active?locationState():tab;
        const handle=tab===active?target:tab.target;
        if(handle.kind!=="file")continue;
        views.push({handle,root:tab===active?root:tab.root,dir:tab===active?dir:tab.dir,
            scroll,selection,preview:reading,source:plain,active:tab===active,vim:tab.vim,numbers:tab.numbers});
    }
    if(!views.length)return;
    try{
        const db=await tabStore();
        const tx=db.transaction("sessions","readwrite");
        tx.objectStore("sessions").put(views,"last");
        tx.onabort=()=>{status.textContent=tr("Cannot save tabs","标签状态保存失败")};
    }catch{status.textContent=tr("Tab storage unavailable","标签存储不可用")}
}
document.addEventListener("visibilitychange",()=>{if(document.hidden)writeTabs()});
window.addEventListener("pagehide",writeTabs);
ui("restore").onclick=async()=>{
    if(restoreInProgress||saving||composing)return;
    restoreInProgress=true;
    clearTimeout(tabsTimer);
    try{
        const db=await tabStore();
        const views=await new Promise((resolve,reject)=>{
            const req=db.transaction("sessions").objectStore("sessions").get("last");
            req.onsuccess=()=>resolve(req.result??[]);req.onerror=()=>reject(req.error);
        });
        let skipped=0;
        for(const view of views.sort((a,b)=>Number(a.active)-Number(b.active))){
            try{
                if(await view.handle.queryPermission({mode:"read"})!=="granted"){skipped++;continue}
                await openFile(view.handle,view.root,view.dir);
                if(!target?.isSameEntry||!await target.isSameEntry(view.handle)){skipped++;continue}
                active.vim=view.vim;
                active.numbers=view.numbers;
                restoreView(view);
            }catch{skipped++}
        }
        if(skipped||!views.length)status.textContent=tr("No saved tabs or access unavailable","无可恢复标签或未获读取权限");
    }finally{restoreInProgress=false}
};

const settings=ui("settings"),dark=ui("dark"),rich=ui("rich");
ui("options").onclick=()=>{settings.hidden=!settings.hidden};
dark.checked=localStorage.getItem("www-markdown.dark")==="1";
rich.checked=localStorage.getItem("www-markdown.rich")!=="0";
document.documentElement.dataset.theme=dark.checked?"dark":"light";
dark.onchange=()=>{
    document.documentElement.dataset.theme=dark.checked?"dark":"light";
    localStorage.setItem("www-markdown.dark",Number(dark.checked));
};
rich.onchange=()=>{
    localStorage.setItem("www-markdown.rich",Number(rich.checked));
    if(session)display();
};
let renderer;
async function renderExtras(ticket){
    const items=main.querySelectorAll("x-equation,pre code.language-mermaid,pre code.language-math,pre code.language-tex,pre code.language-latex");
    if(!items.length)return;
    try{
        renderer??=import("./preview.js").then(async m=>{
            const response=await fetch("./preview.bin");
            if(!response.ok)throw Error("Preview unavailable");
            const stream=response.body.pipeThrough(new DecompressionStream("gzip"));
            const module=await WebAssembly.compileStreaming(new Response(stream,{headers:{"Content-Type":"application/wasm"}}));
            return new Promise((resolve,reject)=>{
                m.default({instantiateWasm(imports,done){
                    WebAssembly.instantiate(module,imports).then(instance=>done(instance,module)).catch(reject);
                    return {};
                }}).then(resolve,reject);
            });
        });
        const api=await renderer;
        for(const item of items){
            if(ticket!==revision)return;
            if(!main.contains(item))continue;
            const data=encoder.encode(item.textContent);
            const p=api._malloc(data.length+9);
            if(!p)throw Error("Memory");
            let result=0;
            try{
                api.HEAPU8.set(data,p+8);api.HEAPU8[p+8+data.length]=0;
                const block=item.tagName==="CODE";
                if(item.classList.contains("language-mermaid")){
                    result=api._diagram_svg(p+8,data.length);
                    if(!result)continue;
                    const image=new Image();
                    const url=URL.createObjectURL(new Blob([api.UTF8ToString(result)],{type:"image/svg+xml"}));
                    urls.add(url);image.alt=item.textContent;image.className="diagram";
                    image.onload=()=>{if(ticket===revision&&main.contains(item))item.parentNode.replaceChildren(image)};
                    image.src=url;
                }else{
                    result=api._math_rgba(p+8,block||item.hasAttribute("type"),p);
                    if(!result)continue;
                    const [w,h]=new Int32Array(api.HEAPU8.buffer,p,2);
                    const canvas=document.createElement("canvas");
                    canvas.width=w;canvas.height=h;canvas.style.width=w/21+"em";
                    canvas.setAttribute("aria-label",item.textContent);
                    const pixels=new Uint8ClampedArray(api.HEAPU8.buffer,result,w*h*4);
                    canvas.getContext("2d").putImageData(new ImageData(pixels,w,h),0,0);
                    if(block)canvas.className="formula";
                    (block?item.parentNode:item).replaceChildren(canvas);
                }
            }finally{if(result)api._free(result);api._free(p)}
        }
    }catch(error){
        renderer=null;
        console.warn("Markdown preview",error);
        if(ticket===revision)status.textContent=tr("Preview module unavailable. Showing source.","扩展预览不可用，保留源码。");
    }
}
