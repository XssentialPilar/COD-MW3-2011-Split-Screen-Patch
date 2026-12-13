// Kenney vector scan conversion and alpha-aware texture baking shared by both pad sets.
import {writeFileSync} from 'node:fs'
import {crc32, deflateSync} from 'node:zlib'
export function raster(d,N,grow=1) {
    const hits=Array.from({length:N},()=>[])
    const tokens=d.match(/[MLQ]|-?\d+(?:\.\d+)?/g)
    let i=0, op, x, y
    function point() {return (Number(tokens[i++])-32)*grow*N/54+N/2}
    function line(a,b) {
        const first=Math.max(0,Math.ceil(Math.min(y,b)-.5))
        const last=Math.min(N,Math.ceil(Math.max(y,b)-.5))
        for(let j=first;j<last;j++)hits[j].push(x+(a-x)*(j+.5-y)/(b-y))
        x=a;y=b
    }
    while(i<tokens.length){
        if(/[MLQ]/.test(tokens[i]))op=tokens[i++]
        const a=point(),b=point()
        if(op==='M'){x=a;y=b;op='L'}
        else if(op==='L')line(a,b)
        else if(op==='Q'){
            const x0=x,y0=y,c=point(),e=point()
            for(let j=1;j<=16;j++){
                const t=j/16,u=1-t
                line(u*u*x0+2*t*u*a+t*t*c,u*u*y0+2*t*u*b+t*t*e)
            }
        }else throw Error('Unexpected path command')
    }
    const mask=new Uint8Array(N*N)
    for(let j=0;j<N;j++){
        const row=hits[j].sort((a,b)=>a-b)
        if(row.length%2)throw Error('Open path')
        for(let k=0;k<row.length;k+=2)
            mask.fill(1,j*N+Math.max(0,Math.ceil(row[k]-.5)),j*N+Math.min(N,Math.ceil(row[k+1]-.5)))
    }
    return mask
}
// Masters, downsampled in premultiplied alpha so the dark rim stays clean.
export function down(src,w) {
    const out=Buffer.alloc(w*w)
    for(let j=0;j<w;j+=2)for(let i=0;i<w;i+=2){
        const o=4*(j*w+i),p=j*w+2*i,b=o+4*w
        const a=src[o+3],c=src[o+7],d=src[b+3],e=src[b+7],sum=a+c+d+e
        if(!sum)continue
        for(let k=0;k<3;k++)out[p+k]=Math.round((a*src[o+k]+c*src[o+4+k]+d*src[b+k]+e*src[b+4+k])/sum)
        out[p+3]=Math.round(sum/4)
    }
    return out
}
// A light morphological pass on each final mip, never on the game frame.
// Locate stair corners by coverage and premultiplied luma, follow the two
// edge runs and blend only the shorter diagonal steps. Leave straight
// strokes, narrow counters and low-contrast metallic gradients untouched.
export function smoothCorners(src,w) {
    const dst=Buffer.from(src),luma=new Float32Array(w*w)
    for(let p=0;p<luma.length;p++){
        const i=p*4
        luma[p]=(.0722*src[i]+.7152*src[i+1]+.2126*src[i+2])*src[i+3]/255
    }
    const alpha=p=>src[4*p+3]
    const contrast=(p,q)=>Math.max(Math.abs(alpha(p)-alpha(q)),Math.abs(luma[p]-luma[q]))
    const span=(p,normal,tangent,limit)=>{
        let n=1
        while(n<limit && contrast(p+n*tangent,p+n*tangent+normal)>42)n++
        return n
    }
    for(let y=1;y<w-1;y++)for(let x=1;x<w-1;x++){
        const p=y*w+x
        const dx=contrast(p,p+1)>contrast(p,p-1)?1:-1
        const dy=contrast(p,p+w)>contrast(p,p-w)?w:-w
        const h=contrast(p,p+dx),v=contrast(p,p+dy)
        if(Math.min(h,v)<48 || contrast(p,p-dx)>.55*h || contrast(p,p-dy)>.55*v)continue
        if(contrast(p+dx,p+dy)>Math.max(h,v)*.60)continue
        const across=span(p,dy,-dx,Math.min(5,dx>0?x+1:w-x))
        const along=span(p,dx,-dy,Math.min(5,dy>0?y+1:w-y))
        if(Math.min(across,along)>2)continue
        const weight=Math.min(.14,Math.min(h,v)/1300)*(w<=32?.65:1)
        const a=alpha(p)*(1-weight), b=alpha(p+dx)*weight*.5, c=alpha(p+dy)*weight*.5
        const sum=a+b+c
        if(!sum)continue
        for(let k=p*4;k<p*4+3;k++)
            dst[k]=Math.round((src[k]*a+src[k+dx*4]*b+src[k+dy*4]*c)/sum)
        dst[p*4+3]=Math.round(sum)
    }
    return dst
}
const be=n=>{const b=Buffer.alloc(4);b.writeUInt32BE(n);return b}
function chunk(name,data){
    const b=Buffer.concat([Buffer.from(name),data])
    return Buffer.concat([be(data.length),b,be(crc32(b))])
}
export function png(path,w,h,data){
    const image=Buffer.alloc(h*(4*w+1))
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
        const dst=y*(w*4+1)+1+x*4,src=(y*w+x)*4
        for(let c=0;c<4;c++)image[dst+c]=data[src+(c===3?3:2-c)]
    }
    writeFileSync(path,Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),
        chunk('IHDR',Buffer.concat([be(w),be(h),Buffer.from([8,6,0,0,0])])),
        chunk('IDAT',deflateSync(image)),chunk('IEND',Buffer.alloc(0))]))
}
