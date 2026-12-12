#include "Vsystolic.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

constexpr int D=ARRAY_DIM;
using Vec=std::vector<int>;
struct Work { int m,n,k; };
struct Counters { long long ticks=0, pauses=0, tiles=0, checks=0; };
Vsystolic* dut;

void cycle() {
    dut->clk=0; dut->eval();
    dut->clk=1; dut->eval();
}

void gemm(Work w, const Vec& a, const Vec& b, bool trim, Counters& cnt,
          std::mt19937* pauses=nullptr) {
    // A working tile can be smaller than the physical array on an edge.
    for (int r=0;r<w.m;r+=D) for (int c=0;c<w.n;c+=D) {
        int rows=std::min(D,w.m-r), cols=std::min(D,w.n-c);
        dut->clear=1; dut->advance=cnt.tiles%2; cycle();
        for (int p=0;p<D*D;p++) if (dut->sums[p]) throw std::runtime_error("clear failed");
        dut->clear=0;
        cnt.tiles++; cnt.ticks++;
        // Last required product reaches (i,j) on tick K-1+i+j.
        int steps=w.k+(trim?rows+cols:2*D)-2;
        for (int t=0;t<steps;t++) {
            if (pauses && (*pauses)()%4==0) {
                std::array<uint32_t,D*D> prev{};
                for (int p=0;p<D*D;p++) prev[p]=dut->sums[p];
                dut->advance=0; dut->west=~uint64_t{0}>>(64-8*D); dut->north=dut->west;
                cycle(); cnt.pauses++; cnt.ticks++;
                for (int p=0;p<D*D;p++)
                    if (prev[p]!=dut->sums[p]) throw std::runtime_error("stall changed output");
            }
            uint64_t left=0, top=0;
            for (int lane=0;lane<D;lane++) {
                int k=t-lane;
                if (k<0 || k>=w.k) continue;
                if (lane<rows) left|=uint64_t(uint8_t(a[(r+lane)*w.k+k]))<<(8*lane);
                if (lane<cols) top |=uint64_t(uint8_t(b[k*w.n+c+lane]))<<(8*lane);
            }
            dut->west=left; dut->north=top; dut->advance=1;
            cycle(); cnt.ticks++;
        }
        for (int i=0;i<D;i++) for (int j=0;j<D;j++) {
            int64_t ref=0;
            if (i<rows && j<cols)
                for (int k=0;k<w.k;k++) ref+=int64_t(a[(r+i)*w.k+k])*b[k*w.n+c+j];
            uint32_t got=dut->sums[D*i+j];
            cnt.checks++;
            if (got!=uint32_t(ref)) {
                std::cerr<<"Mismatch at "<<r+i<<","<<c+j<<" got="<<int32_t(got)<<" ref="<<ref<<"\n";
                throw std::runtime_error("incorrect matrix product");
            }
        }
    }
}

int main(int argc,char** argv) try {
    Verilated::commandArgs(argc,argv);
    Vsystolic model;
    dut=&model;
    std::mt19937 rng(2027), stalls(123);
    auto data=[&](int len){
        Vec x(len);
        for (int& a:x) a=int(rng()%256)-128;
        return x;
    };
    Counters tests;
    // Extreme inputs and random shapes include partial tiles and long reductions.
    for (int i=0;i<300;i++) {
        Work w{int(rng()%21+1),int(rng()%21+1),int(rng()%57+1)};
        if (i==0) w={1,1,1};
        if (i==1) w={D,D,511};
        auto a=data(w.m*w.k), b=data(w.k*w.n);
        if (i<3) {a.assign(a.size(),-128); b.assign(b.size(),i==1?127:-128);}
        gemm(w,a,b,i%2,tests,&stalls);
    }
    std::cerr<<"PASS D="<<D<<" matrices=300 tile_outputs_checked="<<tests.checks
             <<" stall_cycles="<<tests.pauses<<"\n";
    Counters wrap;
    // 262145 * 16384 == 2^32 + 16384. Exercise an actual carry out.
    gemm({1,1,262145},Vec(262145,-128),Vec(262145,-128),true,wrap);
    std::cerr<<"PASS wrap result="<<dut->sums[0]<<" clear priority checked\n";
    rng.seed(2028); // Identical sweep payloads, independent of D-specific stress tests.
    std::cout<<"M,N,K,D,policy,tiles,cycles,useful_macs,pe_slots\n";
    for (Work w : std::vector<Work>{{1,1,32},{1,64,64},{7,9,8},{13,17,27},
                                     {32,32,16},{32,32,128},{49,64,576},{64,64,64}}) {
        auto a=data(w.m*w.k), b=data(w.k*w.n);
        for (bool trim:{false,true}) {
            Counters c;
            gemm(w,a,b,trim,c);
            std::cout<<w.m<<","<<w.n<<","<<w.k<<","<<D<<","<<(trim?"trim":"pad")
                     <<","<<c.tiles<<","<<c.ticks<<","<<w.m*w.n*w.k<<","<<c.ticks*D*D<<"\n";
        }
    }
    dut->final();
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<"\n"; return 1;}
