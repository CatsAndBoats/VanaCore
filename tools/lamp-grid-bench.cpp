// Standalone Windows GPU microbenchmark. From a VS developer prompt: cl /O2 /EHsc lamp-grid-bench.cpp d3d11.lib d3dcompiler.lib dxgi.lib
// Pass cache/flames/<zone>.txt as argv[1]. World-space samples cover a 128x128 patch of ground, not a captured depth image.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>
using Microsoft::WRL::ComPtr;
using namespace std;
using Clock=chrono::steady_clock;
static void ok(HRESULT hr){if(FAILED(hr)){fprintf(stderr,"HRESULT %08lx\n",hr);exit(1);}}
struct Light {float x,y,z,r;};
using Mask=array<unsigned,4>;
struct Data {Light l[76]; Mask cells[256]; unsigned count,pad[3];};
const char* source=R"(
cbuffer C:register(b0){ float4 l[76]; uint4 cells[256]; uint count; }; RWStructuredBuffer<uint4> result:register(u0);
[numthreads(8,8,1)]void main(uint3 t:SV_DispatchThreadID){
 float2 xz=(float2(t.xy)+0.5)/float2(640,360)*128-64;
 float3 p=float3(xz.x,0,xz.y); uint3 mask=0;
 #if MODE==2
 uint2 cell=(uint2)((xz+64)/8); uint3 candidates=cells[cell.y*16+cell.x].xyz;
 [unroll]for(uint g=0;g<3;g++){uint bits=candidates[g]; [loop]while(bits){uint i=g*32+firstbitlow(bits);bits&=bits-1;
 #else
 [loop]for(uint i=0;i<(MODE==1 ? count:76);i++){
 #endif
 float4 a=l[i];float3 d=a.xyz-p;if(a.w>0 && dot(d,d)<a.w*a.w){uint b=1u<<(i%32);if(i<32)mask.x|=b;else if(i<64)mask.y|=b;else mask.z|=b;}
 #if MODE==2
 }
 #endif
 } result[t.y*640+t.x]=uint4(mask,0);})";
static void build(Data& d){
 memset(d.cells,0,sizeof d.cells);
 for(unsigned i=0;i<d.count;i++){auto a=d.l[i];
 int x0=max(0,(int)floor((a.x-a.r+64)/8)),x1=min(15,(int)floor((a.x+a.r+64)/8));
 int z0=max(0,(int)floor((a.z-a.r+64)/8)),z1=min(15,(int)floor((a.z+a.r+64)/8));
 for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++)d.cells[z*16+x][i/32]|=1u<<(i%32);
 }}
int main(int argc,char**argv){if(argc!=2)return 2; vector<Light> replay;ifstream f(argv[1]); Light a;
 while(replay.size()<76 && f>>a.x>>a.y>>a.z>>a.r){a.y-=0.35f;a.r=20;replay.push_back(a);}if(replay.empty())return 2;
 ComPtr<ID3D11Device>d;ComPtr<ID3D11DeviceContext>c;ok(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&c));
 ComPtr<IDXGIDevice> dx;ok(d.As(&dx));ComPtr<IDXGIAdapter> adapter;ok(dx->GetAdapter(&adapter));DXGI_ADAPTER_DESC desc;ok(adapter->GetDesc(&desc));printf("Adapter: %ls\n",desc.Description);
 ComPtr<ID3D11ComputeShader> shader[3];for(int m=0;m<3;m++){char mode[]={char('0'+m),0};D3D_SHADER_MACRO macros[]={{"MODE",mode},{nullptr,nullptr}};ComPtr<ID3DBlob>b,e;
 HRESULT hr=D3DCompile(source,strlen(source),nullptr,macros,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&b,&e);if(e)fprintf(stderr,"%s",(char*)e->GetBufferPointer());ok(hr);ok(d->CreateComputeShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&shader[m]));}
 const UINT bytes=640*360*sizeof(Mask); D3D11_BUFFER_DESC bd={};bd.ByteWidth=bytes;bd.BindFlags=D3D11_BIND_UNORDERED_ACCESS;bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;bd.StructureByteStride=16;
 ComPtr<ID3D11Buffer> out,stage,cb;ok(d->CreateBuffer(&bd,nullptr,&out));ComPtr<ID3D11UnorderedAccessView> u;ok(d->CreateUnorderedAccessView(out.Get(),nullptr,&u));c->CSSetUnorderedAccessViews(0,1,u.GetAddressOf(),nullptr);
 bd={};bd.ByteWidth=bytes;bd.Usage=D3D11_USAGE_STAGING;bd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ok(d->CreateBuffer(&bd,nullptr,&stage));bd={};bd.ByteWidth=sizeof(Data);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;ok(d->CreateBuffer(&bd,nullptr,&cb));c->CSSetConstantBuffers(0,1,cb.GetAddressOf());
 ComPtr<ID3D11Query> q[3];for(int i=0;i<3;i++){D3D11_QUERY_DESC qd={i?D3D11_QUERY_TIMESTAMP:D3D11_QUERY_TIMESTAMP_DISJOINT,0};ok(d->CreateQuery(&qd,&q[i]));}
 for(int ncase=0;ncase<3;ncase++){Data data={};data.count=ncase==0?(unsigned)replay.size():ncase==1?16:48;
 for(unsigned i=0;i<data.count;i++){if(!ncase)data.l[i]=replay[i];else data.l[i]={float((i%8)*16)-56,-6,float((i/8)*16)-40,20};}
 auto start=Clock::now();volatile unsigned sink=0;for(int j=0;j<1000;j++){build(data);sink+=data.cells[j%256][0];}double us=chrono::duration<double,micro>(Clock::now()-start).count()/1000;
 c->UpdateSubresource(cb.Get(),0,nullptr,&data,0,0); vector<Mask> ref(640*360);vector<double> times[3];
 auto readq=[&](int i,void* p,UINT size){HRESULT h;while((h=c->GetData(q[i].Get(),p,size,0))==S_FALSE)Sleep(1);ok(h);};
 for(int run=0;run<25;run++)for(int j=0;j<3;j++){int m=(run+j)%3;c->CSSetShader(shader[m].Get(),nullptr,0);c->Begin(q[0].Get());c->End(q[1].Get());for(int k=0;k<4;k++)c->Dispatch(80,45,1);c->End(q[2].Get());c->End(q[0].Get());c->Flush();D3D11_QUERY_DATA_TIMESTAMP_DISJOINT freq;UINT64 t0,t1;readq(0,&freq,sizeof freq);readq(1,&t0,8);readq(2,&t1,8);if(!freq.Disjoint && run>=4)times[m].push_back((t1-t0)*250./freq.Frequency);
 if(run==0){c->CopyResource(stage.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE map;ok(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&map));if(!m)memcpy(ref.data(),map.pData,bytes);else if(memcmp(ref.data(),map.pData,bytes)){fprintf(stderr,"mask mismatch\n");return 1;}c->Unmap(stage.Get(),0);}}
 printf("%s n=%u build=%.3f us, GPU median/p95 ms:",ncase?"synthetic":"replay",data.count,us);for(auto& v:times){if(v.size()<12)return 3;sort(v.begin(),v.end());printf(" %.4f/%.4f",v[v.size()/2],v[(size_t)ceil(.95*v.size())-1]);}puts("; masks identical");}
}
