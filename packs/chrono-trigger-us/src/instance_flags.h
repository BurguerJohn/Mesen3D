#ifndef CT_INSTANCE_FLAGS
#define CT_INSTANCE_FLAGS
// Shared by HLSL and the D3D11 draw code. The two low bits are the MSH4 role.
#define CT_LIVING 1u
#define CT_HERO 2u
#define CT_TEXTURED 4u
#define CT_MASKED 8u
#define CT_CUTOUT 16u
#define CT_STAGE 32u
#endif
