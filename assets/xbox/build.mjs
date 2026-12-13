// Input Prompts by Kenney (CC0). Bake the SVGs into uncompressed D3D9 tiles.
// Usage: node assets/xbox/build.mjs. No third-party modules required.
import {readFileSync, writeFileSync, mkdirSync, readdirSync} from 'node:fs'
import {raster as rasterize,down,smoothCorners,png} from '../prompt_raster.mjs'
import {fileURLToPath} from 'node:url'
process.chdir(fileURLToPath(new URL('.',import.meta.url)))
const size=256, samples=3, N=size*samples
const clamp=t=>Math.max(0,Math.min(1,t))
const mix=(a,b,t)=>a.map((v,i)=>v+(b[i]-v)*clamp(t))
const tint=(c,k)=>c.map(v=>clamp(v*k/255)*255)
const white=[255,255,255],ink=[9,12,10]
const faces=[[114,196,39],[215,54,42],[43,104,232],[241,176,11]]
const raster=(path,grow)=>rasterize(path,N,grow)
function render(key) {
    const svg=readFileSync(source(key)+'.svg','utf8')
    const paths=Array.from(svg.matchAll(/fill="([^"]+)" d="([^"]+)"/g),m=>[m[1],m[2]])
    const active=paths.find(p=>p[0]==='#E73246')
    // Thumbstick arrows extend past the normal 48-unit keycap box.
    const shape=raster((paths.find(p=>p!==active)||paths[0])[1],key.startsWith('stick_') ? .85 : 1)
    const direction=active&&raster(active[1])
    const color=/^button_color_([abxy])$/.exec(key)
    const id=color?'abxy'.indexOf(color[1]):-1
    const glyph=id<0?null:raster(paths[0][1].slice(paths[0][1].indexOf('M',1)),1.19)
    const pixels=Buffer.alloc(size*size*4)
    const round=key.startsWith('dpad_round'), bright=key.startsWith('button_color')
    const plain=key.includes('outline')
    const face=bright?faces['abxy'.indexOf(key[13])]:[217,223,226]
    const p=Math.round(N/62)
    const edges=[p,-p,p*N,-p*N,...[N+1,N-1,-N+1,-N-1].map(n=>n*Math.round(p*.7))]
    const inked=k=>shape[k]||direction?.[k]
    const arrows=['up','down','left','right'].map(k=>key.endsWith(k)||key.endsWith('all')||
        key.endsWith((k==='up'||k==='down')?'vertical':'horizontal'))
    const triangle=(x,y)=>x>=.29&&x<=.60&&Math.abs(y)<(.60-x)*.88
    function sample(i,j){
        const index=j*N+i,x=(i+.5-N/2)*54/N/24,y=(j+.5-N/2)*54/N/24
        if(id>=0){
            const r=Math.sqrt(x*x+y*y)
            if(r>1.055)return x*x+(y-.065)**2<1.10?[0,0,0,138]:null
            if(r>1)return [...ink,250]
            const c=faces[id], light=Math.exp(-((x+.16)**2*2.2+(y+.67)**2*6))
            const rim=clamp((r-.84)*10.5)
            let paint=tint(c,.83-.33*y+.13*light+.35*Math.exp(-((y-.55)**2)*21))
            paint=mix(paint,white,.34*light*clamp((-y-.10-.26*x*x)*22)+.18*light)
            paint=mix(paint,tint(c,.32-.21*y),rim)
            paint=mix(paint,white,.52*clamp(1-Math.abs(r-.888)*23)*clamp(.66-y))
            if(glyph[index])paint=white
            else if(glyph[index-p*N]||glyph[index-p*N+2]||glyph[index-p*N-2])paint=tint(paint,.45)
            return [...paint,255]
        }
        if(round){
            const r=Math.sqrt(x*x+y*y)
            if(r>1.05)return null
            if(r>1)return [9,11,12,210]
            if((arrows[0]&&triangle(-y,x))||(arrows[1]&&triangle(y,x))||
               (arrows[2]&&triangle(-x,y))||(arrows[3]&&triangle(x,y)))return [239,232,137,254]
            const ax=Math.abs(x),ay=Math.abs(y)
            const d=Math.sqrt(Math.max(0,.57-ax)**2+Math.max(0,.57-ay)**2)
            const band=clamp((d-.243)*24)
            const cross=band*(1-clamp((r-.94)*24))
            const rim=clamp(1-Math.abs(r-.96)*28)
            const bevel=clamp(1-Math.abs(d-.257)*30)*clamp((1-r)*24)
            const sheen=clamp(1-Math.abs(y+.65)*1.7)*.12
            let c=mix([12,16,19],[45,53,58],cross)
            c=mix(c,[160,169,172],.62*rim+.49*bevel+sheen)
            return [...c,Math.round(190+cross*43+rim*35)]
        }
        if(direction?.[index])return [...mix([244,235,132],[153,146,63],(1+y)*.5),255]
        if(shape[index]){
            let c=bright?tint(face,.91-.28*y):mix([224,229,227],[108,115,119],(y+1)/2)
            if(y<-.08-.17*x*x)c=mix(c,white,bright?.27:.42)
            if(!inked(index-N*p))c=mix(c,white,.64)
            if(!inked(index+N*p))c=tint(c,plain?.75:.58)
            return [...c,255]
        }
        for(const d of edges)if(inked(index+d))return [...ink,245]
        return null
    }
    for(let y=0;y<size;y++)for(let x=0;x<size;x++){
        const offset=4*(y*size+x)
        let rgb=[0,0,0],alpha=0
        for(let v=0;v<samples;v++)for(let u=0;u<samples;u++){
            const color=sample(x*samples+u,y*samples+v)
            if(!color)continue
            alpha+=color[3]
            for(let c=0;c<3;c++)rgb[c]+=color[c]*color[3]
        }
        for(let c=0;c<3;c++)pixels[offset+c]=Math.round(rgb[2-c]/(alpha||1))
        pixels[offset+3]=Math.round(alpha/samples**2)
    }
    return pixels
}
function sheet(path,rows,cell,dim) {
    const w=cell*Math.max(...rows.map(r=>r.length)),h=cell*rows.length
    const data=Buffer.alloc(w*h*4)
    for(const [y,row] of rows.entries())for(const [x,key] of row.entries()){
        const index=keys.indexOf(key)
        if(index<0)throw Error(key)
        const img=tiles[index][dim], margin=(cell-dim)/2
        for(let j=0;j<dim;j++)
            data.set(img.subarray(j*4*dim,(j+1)*4*dim),4*((cell*y+margin+j)*w+cell*x+margin))
    }
    png(path,w,h,data)
}
const rows=[
    'button_color_a button_color_b button_color_x button_color_y button_a button_b button_x button_y',
    'button_color_a_outline button_color_b_outline button_color_x_outline button_color_y_outline button_a_outline button_b_outline button_x_outline button_y_outline',
    'dpad dpad_all dpad_up dpad_down dpad_left dpad_right dpad_horizontal dpad_vertical dpad_none',
    'dpad_up_outline dpad_down_outline dpad_left_outline dpad_right_outline dpad_horizontal_outline dpad_vertical_outline',
    'dpad_round dpad_round_all dpad_round_up dpad_round_down dpad_round_left dpad_round_right dpad_round_horizontal dpad_round_vertical',
    ...['l','r'].map(s=>'stick_top_'+s+' stick_side_'+s+' '+'_ _press _up _down _left _right _horizontal _vertical'.split(' ').map(a=>'stick_'+s+(a==='_'?'':a)).join(' ')),
    ...['','_outline'].map(ext=>'lt rt lb rb ls rs button_back button_start button_back_icon button_start_icon'.split(' ').map(k=>k+ext).join(' ')),
    'button_menu button_view button_share guide button_menu_outline button_view_outline button_share_outline guide_outline',
    'elite_paddle_top_left elite_paddle_top_right elite_paddle_bottom_left elite_paddle_bottom_right elite_paddle_top_left_outline elite_paddle_top_right_outline elite_paddle_bottom_left_outline elite_paddle_bottom_right_outline',
    'controller_xbox360 controller_xboxone controller_xboxseries controller_xbox_adaptive'
].map(s=>s.split(' '))
const keys=rows.flat()
const source=k=>k.startsWith('controller_')?k:'xbox_'+k
const originals=readdirSync('.').filter(f=>f.endsWith('.svg'))
if(new Set(keys).size!==originals.length||!keys.every(k=>originals.includes(source(k)+'.svg')))throw Error('Incomplete Xbox set')
mkdirSync('HD',{recursive:true})
const tiles=keys.map((key,id)=>{
    const hd=render(key)
    png('HD/'+source(key)+'.png',size,size,hd)
    const levels={[size]:hd}
    let raw=hd
    for(let w=size;w>16;w/=2){
        raw=down(raw,w)
        levels[w/2]=smoothCorners(raw,w/2)
    }
    return levels
})
const live='button_color_a button_color_b button_color_x button_color_y button_back_icon button_start_icon lb rb lt rt ls rs dpad_round_up dpad_round_down dpad_round_left dpad_round_right stick_l_up stick_l_down stick_l_left stick_l_right stick_r_up stick_r_down stick_r_left stick_r_right'.split(' ')
const runtime=Buffer.concat(live.flatMap(k=>[128,64,32,16].map(w=>tiles[keys.indexOf(k)][w])))
writeFileSync('buttons.bgra',runtime)
sheet('preview.png',rows,92,64)
sheet('detail.png',[live.slice(0,4),live.slice(12,16)],156,128)
sheet('runtime.png',[live.slice(0,8),live.slice(8,16),live.slice(16)],48,32)
sheet('small.png',[live],24,16)
console.log(keys.length,'Xbox SVGs / 256px PNGs;',live.length,'embedded keys;',runtime.length,'bytes')
