// Input Prompts 1.5A, Kenney (CC0). Run with Node 22.2+ from any directory.
import {readFileSync,writeFileSync,mkdirSync,readdirSync} from 'node:fs'
import {fileURLToPath} from 'node:url'
import {raster,down,smoothCorners,png} from '../prompt_raster.mjs'
process.chdir(fileURLToPath(new URL('.',import.meta.url)))
const size=512,N=size*2,unit=N/54
const clamp=x=>Math.max(0,Math.min(1,x))
const colors={cross:[109,173,255],circle:[255,94,97],square:[255,144,213],triangle:[83,238,179]}
const metal=[226,235,243],gold=[255,233,138],steel=[103,119,139],black=[12,15,21]
const keys=readdirSync('Vector').filter(s=>s.endsWith('.svg')).sort().map(s=>s.slice(0,-4))
const common=('button_color_cross button_color_circle button_color_square button_color_triangle '+
    'playstation3_button_select playstation3_button_start trigger_l1 trigger_r1 trigger_l2 trigger_r2 button_l3 button_r3 '+
    'dpad_up dpad_down dpad_left dpad_right stick_l_up stick_l_down stick_l_left stick_l_right '+
    'stick_r_up stick_r_down stick_r_left stick_r_right playstation4_button_share playstation4_button_options '+
    'playstation5_button_create playstation5_button_options').split(' ').map(s=>s.startsWith('playstation')?s:'playstation_'+s)
const order=[...common,...keys.filter(k=>!common.includes(k))]
if(keys.length!==136||order.length!==136||new Set(order).size!==136)throw Error('Incomplete vector pack')
function contours(key){
    const svg=readFileSync('Vector/'+key+'.svg','utf8')
    return [...svg.matchAll(/fill="([^"]+)" d="([^"]+)"/g)].flatMap(([,color,d])=>d.match(/M[^M]+/g).map(path=>{
        const v=path.match(/-?\d+(?:\.\d+)?/g).map(Number)
        const x=v.filter((_,i)=>i%2===0),y=v.filter((_,i)=>i%2)
        const w=Math.max(...x)-Math.min(...x), h=Math.max(...y)-Math.min(...y)
        return {path,color,w,h,y:Math.min(...y),x:Math.min(...x)}
    }))
}
// Signed distance on the supersampled grid keeps bevels even around curves and letters.
function distance(mask){
    const d=new Float32Array(N*N),diag=Math.SQRT2
    for(let j=0;j<N;j++)for(let i=0,k=j*N;i<N;i++,k++){
        if(!j||!i||i===N-1||j===N-1){d[k]=N;continue}
        const c=mask[k]
        d[k]=(mask[k-1]!==c||mask[k+1]!==c||mask[k-N]!==c||mask[k+N]!==c) ? .5 :
            Math.min(d[k-1]+1,d[k-N]+1,d[k-N-1]+diag,d[k-N+1]+diag)
    }
    for(let j=N-2;j>0;j--)for(let i=N-2,k=j*N+i;i>0;i--,k--)
        d[k]=Math.min(d[k],d[k+1]+1,d[k+N]+1,d[k+N+1]+diag,d[k+N-1]+diag)
    for(let i=0;i<d.length;i++)d[i]*=(mask[i]?1:-1)/unit
    return d
}
function render(key){
    const name=key.replace(/^playstation_/,'')
    const face=/^button_(color_)?(triangle|circle|cross|square)(_outline)?$/.exec(name)
    const outline=name.endsWith('_outline'),dpad=name.startsWith('dpad'),analog=name.startsWith('stick_')
    const cap=/^(trigger_|button_[lr]3)/.test(name) && !outline
    const symbol=face && face[2], hue=face?.[1]?colors[symbol]:metal
    const pieces=contours(key)
    const top=Math.max(...pieces.map(p=>Math.max(32-p.x,p.w+p.x-32,32-p.y,p.h+p.y-32)))
    const scale=Math.min(1,24.3/top)
    const mask=(parts,s=scale)=>parts.length ? raster(parts.map(p=>p.path).join(' '),N,s) : null
    const main=face?mask(pieces.filter(p=>p.w<36),symbol==='triangle'?1.18:1.26):mask(pieces)
    const dist=distance(main)
    const active=mask(pieces.filter(p=>p.color==='#E73246'||(analog&&
        (p.y+p.h<=14.2||p.y>=39||p.x+p.w<=13||p.x>=51))))
    const shell=cap?mask(pieces.filter(p=>p.w>27)):null
    const pixels=Buffer.alloc(N*N*4)
    function put(k,col,shade=1,gloss=0,alpha=1){
        const j=k*4
        for(let c=0;c<3;c++)pixels[j+2-c]=Math.round(Math.min(255,Math.max(0,col[c]*shade+gloss)))
        pixels[j+3]=Math.round(255*clamp(alpha))
    }
    for(let j=1;j<N-1;j++)for(let i=1,k=j*N+i;i<N-1;i++,k++){
        const x=(i+.5-N*.5)/unit/24,y=(j+.5-N*.5)/unit/24,d=dist[k]
        if(face){
            const r=Math.sqrt(x*x+y*y)
            if(r>1.055){
                if(x*x+(y-.049)**2<1.121)put(k,black,.25,0,.68)
                continue
            }
            const shine=clamp(.48-y*.74-x*.21),rim=clamp(1-Math.abs(r-.963)*25)
            const reflection=clamp((-.22-.31*x*x-y)*48),glint=Math.exp(-4.5*(x+.21)**2-12*(y+.73)**2)
            if(r>1.005)put(k,black,.31)
            else if(r>.91)put(k,outline?hue:steel,.06+rim*(.45+.43*shine),rim*shine*49)
            else if(d>=0){
                const edge=clamp(1-d/1.02)
                put(k,hue,.97+.08*shine-edge*.24,12+edge*clamp(dist[k+N]-dist[k-N])*64)
            }else if(d>-.9)put(k,black,.37)
            else if(!outline){
                const tint=clamp(1+d/3)*.08+clamp(1-Math.abs(r-.83)*9)*clamp(y)*.08
                put(k,hue,.048+tint,7+shine*11+reflection*(18+glint*28)+glint*29+6*r)
            }else if(r>.85)put(k,black,.35)
            continue
        }
        if(d<0){
            if(shell?.[k])put(k,black,.55,0)
            else if(d>-.92)put(k,black,.32,0,.98)
            else if(d>-2.1)put(k,black,.12,0,.57*clamp((2.1+d)*.91))
            continue
        }
        const light=clamp(.48-.39*y-.11*x)
        const normal=(dist[k+N]-dist[k-N]+.48*(dist[k+1]-dist[k-1]))*unit*.5
        const edge=clamp(1-d/(dpad?2.45:1.52))
        const shine=clamp((-.13-y-.17*x*x)*35)
        const lit=active?.[k],dim=dpad&&!lit&&!outline
        const col=lit?gold:dim?steel:metal
        const albedo=lit?.92+.08*light:dim?.31+.17*light:.66+.27*light
        const bevel=edge*(normal*(dim?40:36)+17*clamp(normal)-9)
        const glint=shine*(dim?16:24)+Math.exp(-6*x*x-16*(y+.73)**2)*16
        put(k,col,albedo,bevel+glint)
    }
    return down(pixels,N)
}
// At 16px a full "OPTIONS" label would have stems 0.6 pixels wide.
// Fit abbreviated legends to the texel grid, without changing the 512px art.
function smallLegend(key,image){
    const labels={playstation3_button_select:'SEL',playstation3_button_start:'STA',
        playstation4_button_share:'SHR',playstation4_button_options:'OPT',playstation_button_analog:'ANA'}
    const text=labels[key.replace(/_outline$/,'')]
    if(!text)return
    const glyph={
        S:[7,4,7,1,7],E:[7,4,6,4,7],L:[4,4,4,4,7],A:[2,5,7,5,5],
        T:[7,2,2,2,2],H:[5,5,7,5,5],R:[6,5,6,5,5],N:[5,7,7,7,5],
        O:[7,5,5,5,7],P:[6,5,6,4,4]
    }
    const h=key.startsWith('playstation4')?6:7
    image.fill(0,0,h*16*4)
    for(let y=0;y<5;y++)for(let x=0;x<11;x++){
        const on=glyph[text[x>>2]][y]&(4>>(x%4))
        image.set(on?[255,250,246,255]:[6,5,4,205],4*((y+h-5)*16+x+2))
    }
}
const tiles=new Map()
mkdirSync('HD',{recursive:true})
for(const key of order){
    const levels={},master=render(key)
    png('HD/'+key+'.png',size,size,master)
    let raw=master
    for(let w=size;w>16;w/=2){
        raw=down(raw,w)
        levels[w/2]=smoothCorners(raw,w/2)
    }
    smallLegend(key,levels[16])
    if(!levels[32].some((a,i)=>i%4===3&&a))throw Error('Empty: '+key)
    tiles.set(key,levels)
}
function sheet(path,rows,cell,w){
    const width=cell*Math.max(...rows.map(r=>r.length)),height=cell*rows.length
    const data=Buffer.alloc(width*height*4)
    for(const [y,row] of rows.entries())for(const [x,key] of row.entries()){
        const image=tiles.get(key)[w],gap=(cell-w)/2
        for(let j=0;j<w;j++)data.set(image.subarray(j*4*w,(j+1)*w*4),4*((cell*y+gap+j)*width+cell*x+gap))
    }
    png(path,width,height,data)
}
const live=[common.slice(0,4).concat(common.slice(6,10)),common.slice(10,16).concat(common.slice(4,6)),common.slice(16,24),common.slice(24)]
sheet('runtime.png',live,46,32)
sheet('small.png',live,22,16)
sheet('detail.png',[common.slice(0,4),common.slice(6,10),common.slice(12,16)],154,128)
const rows=[
    [73,67,69,71,83,65,75,81,74,68,70,72,84,66,76,82],
    [85,86,96,87,91,94,89,98,93,97,88,92,95,90,99],
    [118,119,100,108,106,114,101,109,103,111,105,113,102,110,107,115],
    [116,117,104,112,77,79,78,80,5,7,63,6,8,64],
    [124,132,120,128,125,133,121,129,127,135,123,131,126,134,122,130],
    [11,9,12,10,30,36,33,39,31,37,32,38,34,35],
    [13,16,14,15,22,26,24,25,23,27,19,18,20,21,17,28,29],
    [48,49,55,59,57,58,56,60,52,51,53,54,50,61,62],
    [0,1,2,3,4,44,46,45,47,40,42,41,43]
]
if(new Set(rows.flat()).size!==keys.length||rows.flat().length!==keys.length)throw Error('Incomplete preview')
sheet('preview.png',rows.map(row=>row.map(i=>keys[i])),84,64)
const bgra=Buffer.concat(order.flatMap((key,i)=>(i<28?[128,64,32,16]:[64,32,16]).map(w=>tiles.get(key)[w])))
writeFileSync('buttons.bgra',bgra)
writeFileSync('index.json',JSON.stringify(order,null,2)+'\n')
console.log(order.length,'PlayStation SVGs, 512px masters,',bgra.length,'embedded bytes')
