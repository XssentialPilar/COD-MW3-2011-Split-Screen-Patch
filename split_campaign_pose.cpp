#include "split_local_menu.h"

namespace {
using U32=unsigned;
using U8=unsigned char;
struct Rotation { float x,y,z,w; };
struct Bone { Rotation q; float position[3],scale; };
template<class T> T read(const U8* p,U32 i) {
    return *reinterpret_cast<const T*>(p+i);
}
Rotation multiply(Rotation a,Rotation b) {
    return {
        a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
        a.w*b.y+a.y*b.w+a.z*b.x-a.x*b.z,
        a.w*b.z+a.z*b.w+a.x*b.y-a.y*b.x,
        a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z
    };
}
void halfAngle(float degrees,float limit,float& s,float& c) {
    if (!(degrees>=-360.f && degrees<=360.f)) degrees=0;
    if (degrees>180.f) degrees-=360.f;
    if (degrees< -180.f) degrees+=360.f;
    if (degrees>limit) degrees=limit;
    if (degrees< -limit) degrees=-limit;
    asm volatile("fsincos" : "=t"(c), "=u"(s) : "0"(degrees*0.00872664626f));
}
Rotation torso(U32 slot) {
    // The client blends two back controllers. Both destination joints are
    // absent on the SP rig. Use their combined *relative* rotation, never
    // a second copy of the world yaw or the current viewer's camera.
    const auto* entity=reinterpret_cast<const U8*>(0x9ac010+0x194*slot);
    const float* ctrl=reinterpret_cast<const float*>(0xa862c0+0x48*slot);
    if (read<const float*>(entity,0x34)!=ctrl)
        ctrl=reinterpret_cast<const float*>(0x1355fec+0x1b4*slot+0x88);
    float sp,cp,sy,cy;
    halfAngle(ctrl[0]+ctrl[3],65.f,sp,cp);
    halfAngle(ctrl[1]+ctrl[4],70.f,sy,cy);
    return {-sy*sp,cy*sp,sy*cp,cy*cp};
}
// In both Manhattan uniforms the lower spine (5) is a direct child of
// j_mainroot (1). The SO clips use a torso_stabilizer in between. Restore
// that local basis before IW5 computes the child and its descendants.
void adapt(const U8* model,U8* parts) {
    const U8* obj=parts-0x14;
    const U32 id=read<unsigned short>(obj,6);
    if (id<1 || id>2 || !model || model[5]!=1 || model[4]<6) return;
    const auto entity=reinterpret_cast<const U8*>(0x1197ad8+624*(id-1));
    const auto index=read<unsigned short>(entity,0x25c);
    if (!index || index>=2048 || reinterpret_cast<const U8* const*>(0x13c0220)[index]!=model)
        return;
    const auto* parents=read<const U8*>(model,0x28);
    const auto* bind=read<const Bone*>(model,0x38);
    auto* pose=read<Bone*>(obj,0x78);
    if (!parents || parents[4]!=4 || !bind || !pose) return;
    const auto a=bind[1].q;
    const Rotation basis={-a.x,-a.y,-a.z,a.w};
    pose[5].q=multiply(basis,multiply(torso(id-1),pose[5].q));
}
}

extern "C" __attribute__((section(".entry")))
void campaign_pose(const U8* model,U8* parts,U32 first,U32* pending,U32* control,U32* extra) {
    if (first==1 && *reinterpret_cast<const U32*>(CAMPAIGN_PLAYING)==1 &&
        (*pending & (0x80000000u>>5))) adapt(model,parts);
    reinterpret_cast<decltype(&campaign_pose)>(0x630b50)(model,parts,first,pending,control,extra);
}
