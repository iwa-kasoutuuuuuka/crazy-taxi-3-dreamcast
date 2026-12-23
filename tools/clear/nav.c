/* for search.c: a grid of the drivable ground of a city, and the way to a goal (Dijkstra). */
#include <string.h>
#include <math.h>
void *cs_mem(unsigned long);          /* zeroed, outside the memory of the game */
#define LAY 8
static float x0, z0, st; static int nx, nz, nn; static int *first; static unsigned char *cnt; static float *Y, *cost, *pen; static int *cell_, *nxt; static unsigned char *mask, *near_;
static const float *W; static int nw; static int *wf, *wl;
static const int DX[8] = {1,1,0,-1,-1,-1,0,1}, DZ[8] = {0,1,1,1,0,-1,-1,-1};
static float tri(const float *a, const float *b, const float *c, float x, float z) {
    float d = (b[2]-c[2])*(a[0]-c[0]) + (c[0]-b[0])*(a[2]-c[2]), u, v; if (fabsf(d) < 1e-6f) return -1e9f;
    u = ((b[2]-c[2])*(x-c[0]) + (c[0]-b[0])*(z-c[2]))/d; v = ((c[2]-a[2])*(x-c[0]) + (a[0]-c[0])*(z-c[2]))/d; if (u < -.01f || v < -.01f || u+v > 1.01f) return -1e9f; return u*a[1] + v*b[1] + (1-u-v)*c[1];
}
static int blocked(float ax, float az, float bx, float bz, float y, int c) {
    int k; float dx = bx-ax, dz = bz-az;
    for (k = wf[c]; k < wf[c+1]; k++) { const float *w = W + 8*wl[k]; unsigned f; memcpy(&f, w+5, 4); if (w[6] > y+25 || w[5] < y+8) continue;
        float tx = -w[1]*w[7], tz = w[0]*w[7], q0 = w[2]-ax, q1 = w[3]-az, d = dx*tz - dz*tx; if (fabsf(d) < 1e-6f) continue; float u = (q0*tz - q1*tx)/d, v = (q0*dz - q1*dx)/d; if (u < -.02f || u > 1.02f || v < -.02f || v > 1.02f) continue;
        if ((f & 1) && dx*w[0] + dz*w[1] < 0) continue; return 1; }
    return 0;
}
int nav_build(const float *q, const int *nv, int n, const float *w, int nwall, float ax, float az, float bx, float bz, float step) {
    int i, j, k, c, p; x0 = ax; z0 = az; st = step; nx = (int)((bx-ax)/step)+1; nz = (int)((bz-az)/step)+1; W = w; nw = nwall; float *tmp = cs_mem(sizeof(float)*(size_t)(nx*nz)*LAY); cnt = cs_mem((size_t)(nx*nz));
    for (i = 0; i < n; i++) { const float *v = q + 12*i; float a=1e9f,b=-1e9f,e=1e9f,f=-1e9f; for (k = 0; k < nv[i]; k++) { if (v[3*k]<a)a=v[3*k]; if (v[3*k]>b)b=v[3*k]; if (v[3*k+2]<e)e=v[3*k+2]; if (v[3*k+2]>f)f=v[3*k+2]; }
        for (j = (int)ceilf((e-z0)/st); j <= (int)((f-z0)/st); j++) for (p = (int)ceilf((a-x0)/st); p <= (int)((b-x0)/st); p++) { if (p<0||j<0||p>=nx||j>=nz) continue; float x = x0+p*st, z = z0+j*st, y = tri(v,v+3,v+6,x,z); if (y < -1e8f && nv[i] > 3) { y = tri(v,v+6,v+9,x,z); if (y < -1e8f) y = tri(v,v+3,v+9,x,z); if (y < -1e8f) y = tri(v+3,v+6,v+9,x,z); } if (y < -1e8f) continue; c = j*nx+p;
            for (k = 0; k < cnt[c]; k++) if (fabsf(tmp[c*LAY+k]-y) < 40) { if (y > tmp[c*LAY+k]) tmp[c*LAY+k] = y; break; } if (k == cnt[c] && k < LAY) tmp[c*LAY+cnt[c]++] = y; } }
    first = cs_mem(4*(size_t)(nx*nz+1)); for (nn = c = 0; c < nx*nz; c++) { first[c] = nn; nn += cnt[c]; } first[c] = nn; Y = cs_mem(4*(size_t)nn); cost = cs_mem(4*(size_t)nn); pen = cs_mem(4*(size_t)nn); cell_ = cs_mem(4*(size_t)nn); nxt = cs_mem(4*(size_t)nn); mask = cs_mem((size_t)nn); near_ = cs_mem((size_t)nn);
    for (c = 0; c < nx*nz; c++) for (k = 0; k < cnt[c]; k++) { Y[first[c]+k] = tmp[c*LAY+k]; cell_[first[c]+k] = c; }
    wf = cs_mem(4*(size_t)(nx*nz+2)); for (p = 0; p < 2; p++) { for (i = 0; i < nw; i++) { const float *v = w+8*i; int m = (int)(v[7]/(st*.5f))+1, lx=-9,lz=-9,h; for (h = 0; h <= m; h++) { int u = (int)((v[2]-v[1]*v[7]*h/m-x0)/st), t = (int)((v[3]+v[0]*v[7]*h/m-z0)/st), dx, dz; if (u==lx&&t==lz) continue; lx=u; lz=t; for (dz=-1;dz<=1;dz++) for (dx=-1;dx<=1;dx++) { if (u+dx<0||t+dz<0||u+dx>=nx||t+dz>=nz) continue; c=(t+dz)*nx+u+dx; if (!p) wf[c+2]++; else wl[wf[c+1]++]=i; } } }
        if (!p) { for (c = 0; c < nx*nz; c++) wf[c+2] += wf[c+1]; wl = cs_mem(4*(size_t)(wf[nx*nz+1]+1)); } }
    for (i = 0; i < nn; i++) { c = cell_[i]; int a = c%nx, b = c/nx; for (k = 0; k < 8; k++) { int u = a+DX[k], t = b+DZ[k]; if (u<0||t<0||u>=nx||t>=nz||!cnt[t*nx+u]) { near_[i] = 1; continue; } if (blocked(x0+a*st,z0+b*st,x0+u*st,z0+t*st,Y[i],c)) near_[i] = 1; else mask[i] |= (unsigned char)(1<<k); } }
    for (p = 2; p < 4; p++) for (i = 0; i < nn; i++) if (!near_[i]) { c = cell_[i]; for (k = 0; k < 8; k++) { int e = c + DX[k] + DZ[k]*nx, l; for (l = first[e]; l < first[e+1]; l++) if (near_[l] == p-1 && fabsf(Y[l]-Y[i]) < 60) near_[i] = (unsigned char)p; } }      /* one and two cells from a wall */
    return nn;
}
static int *H, hn, *pos_; static void up(int i) { int v=H[i]; while (i && cost[H[(i-1)/2]]>cost[v]) { H[i]=H[(i-1)/2]; pos_[H[i]]=i; i=(i-1)/2; } H[i]=v; pos_[v]=i; }
static void down(int i) { int v=H[i]; for (;;) { int c=2*i+1; if (c>=hn) break; if (c+1<hn && cost[H[c+1]]<cost[H[c]]) c++; if (cost[H[c]]>=cost[v]) break; H[i]=H[c]; pos_[H[i]]=i; i=c; } H[i]=v; pos_[v]=i; }
static int node(const float *p, float tol) { int a=(int)floorf((p[0]-x0)/st+.5f), b=(int)floorf((p[2]-z0)/st+.5f), r, i, j, k, best=-1; float m=1e30f; for (r=1;r<5&&best<0;r++) for (j=b-r;j<=b+r;j++) for (i=a-r;i<=a+r;i++) { if (i<0||j<0||i>=nx||j>=nz) continue; int c=j*nx+i; for (k=first[c];k<first[c+1];k++) { float dx=x0+i*st-p[0],dz=z0+j*st-p[2],dy=(Y[k]-p[1])*3; if (fabsf(dy)>3*tol) continue; float d=dx*dx+dz*dz+dy*dy; if (d<m) m=d,best=k; } } return best; }
int nav_field(const float *t, float *out, int *nx_) {                    /* cost from every node to t, forward moves */
    int i, k, l; if (!H) { H=cs_mem(4*(size_t)nn); pos_=cs_mem(4*(size_t)nn); } for (i=0;i<nn;i++) cost[i]=1e9f,pos_[i]=-1,nxt[i]=-1; hn=0;
    for (i=0;i<nn;i++) { float x=x0+(cell_[i]%nx)*st-t[0], z=z0+(cell_[i]/nx)*st-t[2]; if (x*x+z*z<t[3]*t[3]*.36f && fabsf(Y[i]-t[1])<t[4]) { cost[i]=.3f*sqrtf(x*x+z*z); H[hn]=i; pos_[i]=hn; up(hn++); } }
    if (!hn) { i=node(t,5000); if (i<0) return 0; cost[i]=0; H[0]=i; pos_[i]=0; hn=1; }
    while (hn) { int b=H[0], c=cell_[b], bx=c%nx, bz=c/nx; pos_[b]=-2; if (--hn) { H[0]=H[hn]; pos_[H[0]]=0; down(0); }
        for (k=0;k<8;k++) { int ax=bx-DX[k], az=bz-DZ[k]; if (ax<0||az<0||ax>=nx||az>=nz) continue; float d=(k&1?1.4142f:1.f)*st; int e=az*nx+ax; for (l=first[e];l<first[e+1];l++) { if (pos_[l]==-2 || !(mask[l]>>k&1)) continue; float dy=Y[b]-Y[l]; if (dy>d*.55f+8 || dy<-500) continue;
            { int m, over=0; if (dy<-(d*.6f+10)) { for (m=first[c];m<first[c+1];m++) if (Y[m]>Y[b]+1 && Y[m]<=Y[l]+d*.55f+8) over=1; } if (over) continue; }      /* falls on the highest floor */
            float w=d*(1.f+(near_[l]==1?1.8f:near_[l]==2?.7f:near_[l]==3?.2f:0)+(dy>0?dy/d:0))+(dy<-60?250.f:0)+pen[l], v=cost[b]+w; if (v<cost[l]) { cost[l]=v; nxt[l]=b; if (pos_[l]<0) { H[hn]=l; pos_[l]=hn; up(hn++); } else up(pos_[l]); } } } }
    memcpy(out,cost,4*(size_t)nn); memcpy(nx_,nxt,4*(size_t)nn); return 1;
}
float nav_aim(const float *f, const int *n, const float *p, int steps, float *o) { int i=node(p,60), k; if (i<0) i=node(p,400); if (i<0) return 2e9f; float c=f[i]; for (k=0;k<steps&&n[i]>=0;k++) i=n[i]; o[0]=x0+(cell_[i]%nx)*st; o[1]=Y[i]; o[2]=z0+(cell_[i]/nx)*st; return c; }
void nav_pen(const float *p, float r, float v) { int i; for (i=0;i<nn;i++) { float x=x0+(cell_[i]%nx)*st-p[0], z=z0+(cell_[i]/nx)*st-p[2], y=Y[i]-p[1]; if (x*x+z*z<r*r && fabsf(y)<120) pen[i]+=v; } }
void nav_nodes(float *o) { int i; for (i=0;i<nn;i++) { o[4*i]=x0+(cell_[i]%nx)*st; o[4*i+1]=Y[i]; o[4*i+2]=z0+(cell_[i]/nx)*st; o[4*i+3]=mask[i]; } }
