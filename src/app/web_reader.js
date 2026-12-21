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
    document.querySelector("#open").textContent=tr("Open","打开");
    toggle.textContent=source?tr("Preview","预览"):tr("Source","源码");
}
language.onclick=()=>{
    localStorage.setItem("explorer.language",tr("zh","en"));
    translate();styleReading();
};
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
    return {file:await (await folder.getFileHandle(name)).getFile(),dir:parts};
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
    ui("wrapLabel").hidden=!source;
    ui("toc").textContent=tr("Contents","目录")+" t";
    toggle.textContent=(source?tr("Preview","预览"):tr("Source","源码"))+" s";
    ui("keys").setAttribute("aria-label",tr("Keyboard shortcuts","快捷键帮助"));
    ui("wrapLabel").querySelector("span").textContent=tr("Wrap","换行");
    wrap.checked=localStorage.getItem("reader.text.wrap")!=="0";
    const el=source?ui("plain"):main;
    if(!el)return;
    el.style.fontSize=size+"px";
    if(source)el.style.whiteSpace=wrap.checked?"pre-wrap":"pre";
}
function keepPosition(change){
    const blocks=()=>source?[...main.querySelectorAll("#plain>span")]:[...main.children];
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
    const items=main.querySelectorAll(source?"#plain>span":"h1,h2,h3,h4,h5,h6");
    for(const el of items){
        const match=source?/^(#{1,6}) +(.+)/.exec(el.textContent):null;
        if(source&&!match)continue;
        add(source?match[2]:el.textContent,()=>el.scrollIntoView(),source?match[1].length:Number(el.tagName[1]));
    }
    outline.showModal();
};
ui("keys").onclick=()=>{
    outline.replaceChildren();
    const close=document.createElement("button");
    close.textContent=tr("Close","关闭")+" · Esc";
    close.onclick=()=>outline.close();
    outline.append(close);
    const rows=[[tr("Key","按键"),tr("Action","操作")],["t",tr("Contents","目录")],
        ["s",tr("Source / preview","源码 / 预览")],["+ / −",tr("Text size","字号")],
        ["?",tr("Shortcuts","快捷键帮助")],["Esc",tr("Close","关闭")]];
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
    if(event.ctrlKey||event.metaKey||event.altKey||event.repeat||toggle.disabled)return;
    if(outline.open){
        if(event.key==="?")outline.close();
        return;
    }
    const id=new Map([["t","toc"],["s","source"],["+","more"],["-","less"],["?","keys"]]).get(event.key);
    if(id){event.preventDefault();ui(id).click()}
});
const footer=document.querySelector("footer");
new ResizeObserver(()=>document.body.style.paddingBottom=(footer.offsetHeight+24)+"px").observe(footer);
function display() {
    document.querySelector("footer").hidden=false;
    const ticket=++revision;
    for (const url of urls) URL.revokeObjectURL(url);
    urls.clear();
    toggle.disabled=false; toggle.textContent=source?tr("Preview","预览"):tr("Source","源码");
    if (source) {
        const pre=document.createElement("pre");pre.id="plain";
        for(const block of text.split(/(?=^#{1,6} )/m)){
            const span=document.createElement("span");span.textContent=block;pre.append(span);
        }
        main.replaceChildren(pre);styleReading();return;
    }
    const template=document.createElement("template");
    template.innerHTML=render(text);
    const tree=template.content;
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
                        await openFile(next.file,root,next.dir);
                    }
                    jump(hash);
                } catch(error) {status.textContent=error.message;}
            };
        }
    }
    main.replaceChildren(tree);styleReading();
}
async function openFile(handle,parent=null,parts=[]) {
    try {
        const file=handle.kind==="file"?await handle.getFile():handle;
        if (!/\.(md|markdown)$/i.test(file.name)) throw Error(tr("Choose a Markdown file","请选择 Markdown 文件"));
        text=await file.text(); dir=parts; root=parent; source=false;
        document.querySelector("#file").textContent=file.name;
        document.title=file.name+" · xie";status.textContent="";
        display();window.scrollTo(0,0);
    } catch(error) {status.textContent=error.message;}
}
toggle.onclick=()=>keepPosition(()=>{source=!source;display()});
input.onchange=()=>{if(input.files.length) openFile(input.files[0]);};
document.querySelector("#open").onclick=()=>input.click();
if (window.opener) {
    function receive(event) {
        if (event.origin!==location.origin || event.source!==window.opener || event.data?.type!=="xie:open") return;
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
    window.opener.postMessage({type:"xie:ready"},location.origin);
}
