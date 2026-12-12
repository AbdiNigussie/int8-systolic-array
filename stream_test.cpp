#include "Vstream.h"
#include "verilated_vcd_c.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>
using namespace std;
constexpr int D=ARRAY_DIM, banks=BUFFERS;
using Vec=vector<int>;
using Packet=array<uint32_t,8>;
void require(bool ok,const char* why){if(!ok) throw runtime_error(why);}
struct Count {int cycles=0,wait=0,overlap=0,drain=0,input=0,output=0;};
struct Bench {
    Vstream s;
    VerilatedVcdC wave;
    bool record=false;
    int t=0;
    mt19937 rng{123};
    void edge(bool clock){
        s.clk=clock; s.eval(); if(record) wave.dump(t++);
    }
    void reset(){
        s.reset=1; s.cmd_valid=0; s.in_valid=0; s.out_ready=0; s.pause=0;
        edge(0);edge(1);s.reset=0;
    }
    Count execute(int m,int n,int k,int bw,const Vec& a,const Vec& b,bool randomize){
        Count total;
        for(int i=0;i<m;i+=D) for(int j=0;j<n;j+=D){
            int r=min(D,m-i),c=min(D,n-j);
            s.rows=r; s.cols=c; s.depth=k; s.cmd_valid=1;s.in_valid=0;s.out_ready=0;
            edge(0); require(s.cmd_ready,"dead command");edge(1);total.cycles++;s.cmd_valid=0;
            // Inactive rows/columns and unused K bytes are deliberately nonzero.
            vector<uint8_t> stream;
            for(int p=0;p<(k+7)/8*8;p++){
                for(int x=0;x<D;x++) stream.push_back(x<r&&p<k?a[(i+x)*k+p]:123);
                for(int y=0;y<D;y++) stream.push_back(y<c&&p<k?b[p*n+j+y]:97);
            }
            int sent=0,received=0,credit=0,timeout=0;
            Packet prev{};
            bool blocked=false;
            while(received<D*D){
                require(++timeout<100*k+500,"stream timeout");
                s.pause=randomize&&rng()%5==0;
                s.in_valid=0;s.out_ready=0;edge(0);
                require(s.occupancy<=banks,"buffer overflow");
                if(s.in_ready||s.out_valid){
                    require(!(s.in_ready&&s.out_valid),"shared port conflict");
                    if(!randomize||rng()%4) credit+=bw;
                    if(s.in_ready){
                        require(sent+32<=int(stream.size()),"extra fetch");
                        for(int w=0;w<8;w++){
                            uint32_t data=0;
                            for(int l=0;l<4;l++) data|=uint32_t(stream[sent+4*w+l])<<(8*l);
                            s.in_data[w]=data;
                        }
                        s.in_valid=credit>=32;
                    } else s.out_ready=credit>=32;
                    if(credit>=32) credit-=32;
                }
                s.eval();
                if(s.in_valid){sent+=32;total.input+=32;}
                if(s.out_valid) total.drain++;
                else if(!s.advancing) total.wait++;
                else if(s.in_ready) total.overlap++;
                if(blocked){
                    require(s.out_valid,"lost stalled result");
                    for(int w=0;w<8;w++) require(prev[w]==s.out_data[w],"stalled data changed");
                }
                blocked=s.out_valid&&!s.out_ready;
                if(blocked) for(int w=0;w<8;w++) prev[w]=s.out_data[w];
                if(s.out_valid&&s.out_ready){
                    require(bool(s.out_last)==(received+8==D*D),"bad last");
                    for(int w=0;w<8;w++){
                        int x=received/D,y=received%D;
                        int64_t ref=0;
                        if(x<r&&y<c) for(int p=0;p<k;p++) ref+=int64_t(a[(i+x)*k+p])*b[p*n+j+y];
                        if(uint32_t(ref)!=s.out_data[w]){
                            cerr<<"shape "<<m<<","<<n<<","<<k<<" tile "<<i<<","<<j
                                <<" output "<<x<<","<<y<<" expected "<<ref<<" got "<<int32_t(s.out_data[w])<<"\n";
                            throw runtime_error("scalar mismatch");
                        }
                        received++;
                    }
                    total.output+=32;
                }
                edge(1); total.cycles++;
            }
            require(sent==int(stream.size()),"incomplete fill");
        }
        return total;
    }
};

int main(int argc,char** argv) try {
    Verilated::commandArgs(argc,argv);
    Verilated::traceEverOn(true);
    Bench h;
    h.reset();
    if(D==4&&banks==2){
        h.s.trace(&h.wave,1); h.wave.open("results/buffers.vcd");h.record=true;
        h.execute(3,4,17,8,Vec(51,2),Vec(68,-5),false);
        h.wave.close();h.record=false;
    }
    h.reset();
    mt19937 rng(2027);
    for(int i=0;i<70;i++){
        int m=1+rng()%14,n=1+rng()%14,k=1+rng()%55;
        if(i==0) m=n=k=8;
        Vec a(m*k),b(k*n);
        for(int& x:a) x=int(rng()%256)-128;
        for(int& x:b) x=int(rng()%256)-128;
        if(i==0) for(int p=0;p<k*n;p++) b[p]=p/n==p%n;
        if(i==1) fill(a.begin(),a.end(),0);
        if(i==2){fill(a.begin(),a.end(),-128);fill(b.begin(),b.end(),127);}
        h.execute(m,n,k,8,a,b,true);
    }
    cerr<<"PASS D="<<D<<" banks="<<banks<<" randomized pause matrices=70\n";
    cout<<"M,N,K,D,banks,Bpc,cycles,wait,overlap,drain,in_bytes,out_bytes,digest\n";
    for(auto shape:vector<array<int,3>>{{2,2,3},{7,9,8},{15,17,64},{32,32,128},
           {1,64,64},{49,16,72},{16,32,16},{9,8,27}}){
        auto [m,n,k]=shape;
        Vec a(m*k),b(k*n);
        uint32_t hash=2166136261u;
        for(auto* mat:{&a,&b}) for(int& v:*mat){
            v=int(rng()%256)-128;
            hash=(hash^uint8_t(v))*16777619u;
        }
        for(int bw:{4,8,16,32}){
            auto q=h.execute(m,n,k,bw,a,b,false);
            cout<<m<<","<<n<<","<<k<<","<<D<<","<<banks<<","<<bw<<","<<q.cycles
                <<","<<q.wait<<","<<q.overlap<<","<<q.drain<<","<<q.input<<","<<q.output<<","<<hash<<"\n";
        }
    }
    h.s.final();return 0;
} catch(const exception& e){cerr<<e.what()<<"\n";return 1;}
