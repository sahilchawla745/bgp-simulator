#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <queue>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
using namespace std;

static const int PROVIDER=0,PEER=1,CUSTOMER=2,ORIGIN=3;

struct Route {
    vector<int> path;
    int nextHop=0,rel=PROVIDER;
    uint8_t prefixId=0;
    bool invalid=false,exists=false;
};
struct AS {
    int asn=0,rank=-1;
    bool rov=false;
    vector<int> providers,customers,peers;
};

static vector<AS> nodes;
static unordered_map<int,int> idOf;
static vector<vector<int>> ranks;
static vector<Route> gBest;
static vector<vector<Route>> gRecv;

static void resetAll(){nodes.clear();idOf.clear();ranks.clear();gBest.clear();gRecv.clear();}

static int getId(int asn){
    auto it=idOf.find(asn);
    if(it!=idOf.end())return it->second;
    int id=(int)nodes.size();
    idOf[asn]=id;
    nodes.push_back({});
    nodes.back().asn=asn;
    return id;
}

static void sortUniq(vector<int>& v){sort(v.begin(),v.end());v.erase(unique(v.begin(),v.end()),v.end());}
static bool hasAsn(const vector<int>& p,int a){for(int x:p)if(x==a)return true;return false;}
static bool better(const Route& a,const Route& b){
    if(!b.exists)return true;
    if(a.rel!=b.rel)return a.rel>b.rel;
    if(a.path.size()!=b.path.size())return a.path.size()<b.path.size();
    return a.nextHop<b.nextHop;
}

static void loadGraph(const char* path){
    FILE* f=fopen(path,"r");if(!f)return;
    char line[256];
    while(fgets(line,sizeof(line),f)){
        if(line[0]=='#'||line[0]=='\n'||line[0]=='\r')continue;
        const char* p=line;
        auto pi=[&p](){bool n=*p=='-';if(n)p++;int v=0;while(*p>='0'&&*p<='9')v=v*10+(*p++-'0');return n?-v:v;};
        int a=pi();if(*p=='|')p++;int b=pi();if(*p=='|')p++;int r=pi();
        int ia=getId(a),ib=getId(b);
        if(r==-1){nodes[ia].customers.push_back(ib);nodes[ib].providers.push_back(ia);}
        else if(r==0){nodes[ia].peers.push_back(ib);nodes[ib].peers.push_back(ia);}
    }
    fclose(f);
    for(auto& n:nodes){sortUniq(n.providers);sortUniq(n.customers);sortUniq(n.peers);}
}

static bool buildRanks(){
    int N=(int)nodes.size();
    vector<int> cc(N);
    for(int i=0;i<N;++i)cc[i]=(int)nodes[i].customers.size();
    queue<int> q;
    for(int i=0;i<N;++i)if(cc[i]==0){nodes[i].rank=0;q.push(i);}
    int seen=0,mr=0;
    while(!q.empty()){
        int u=q.front();q.pop();++seen;
        for(int pv:nodes[u].providers){
            int nr=nodes[u].rank+1;
            if(nodes[pv].rank<nr){nodes[pv].rank=nr;if(nr>mr)mr=nr;}
            if(--cc[pv]==0)q.push(pv);
        }
    }
    if(seen!=N)return false;
    ranks.assign(mr+1,{});
    for(int i=0;i<N;++i)ranks[nodes[i].rank].push_back(i);
    return true;
}

static void loadRov(const char* path){
    FILE* f=fopen(path,"r");if(!f)return;
    char line[64];
    while(fgets(line,sizeof(line),f)){
        if(line[0]<'0'||line[0]>'9')continue;
        nodes[getId(atoi(line))].rov=true;
    }
    fclose(f);
}

struct Seed{int asn;uint8_t pid;bool inv;};

static vector<Seed> loadAnns(const char* path,vector<string>& pfxs){
    vector<Seed> seeds;
    unordered_map<string,uint8_t> pfxId;
    FILE* f=fopen(path,"r");if(!f)return seeds;
    char line[256];
    fgets(line,sizeof(line),f);
    while(fgets(line,sizeof(line),f)){
        char* p=line;
        int asn=atoi(p);while(*p&&*p!=',')p++;if(*p)p++;
        char* ps=p;while(*p&&*p!=','&&*p!='\n'&&*p!='\r')p++;
        string pfx(ps,p);if(*p==',')p++;
        bool inv=(*p=='T'||*p=='t'||*p=='1');
        auto it=pfxId.find(pfx);
        uint8_t pid;
        if(it==pfxId.end()){pid=(uint8_t)pfxs.size();pfxId[pfx]=pid;pfxs.push_back(pfx);}
        else pid=it->second;
        getId(asn);
        seeds.push_back({asn,pid,inv});
    }
    fclose(f);
    return seeds;
}

static void resetSim(int N){
    for(auto& r:gBest){r.exists=false;r.path.clear();}
    for(auto& v:gRecv)v.clear();
    if((int)gBest.size()<N){gBest.resize(N);gRecv.resize(N);}
}

static void tryQ(const Route& fr,int rv,int sv,int rel){
    if(nodes[rv].rov&&fr.invalid)return;
    if(hasAsn(fr.path,nodes[rv].asn))return;
    Route r;
    r.path.reserve(fr.path.size()+1);
    r.path.push_back(nodes[rv].asn);
    r.path.insert(r.path.end(),fr.path.begin(),fr.path.end());
    r.nextHop=nodes[sv].asn;r.prefixId=fr.prefixId;
    r.rel=rel;r.invalid=fr.invalid;r.exists=true;
    gRecv[rv].push_back(std::move(r));
}

static void drain(int id){
    for(auto& r:gRecv[id])if(better(r,gBest[id]))gBest[id]=std::move(r);
    gRecv[id].clear();
}

static void simulate(const vector<Seed>& seeds){
    int N=(int)nodes.size();resetSim(N);
    for(const Seed& s:seeds){
        int id=idOf.at(s.asn);
        Route r;r.path={s.asn};r.nextHop=s.asn;r.prefixId=s.pid;
        r.rel=ORIGIN;r.invalid=s.inv;r.exists=true;
        if(better(r,gBest[id]))gBest[id]=std::move(r);
    }
    int nr=(int)ranks.size();
    for(int rk=0;rk<nr;++rk){
        for(int u:ranks[rk])drain(u);
        for(int u:ranks[rk]){
            const Route& c=gBest[u];if(!c.exists)continue;
            if(c.rel==ORIGIN||c.rel==CUSTOMER)
                for(int v:nodes[u].providers)tryQ(c,v,u,CUSTOMER);
        }
    }
    for(int u=0;u<N;++u){
        const Route& c=gBest[u];if(!c.exists)continue;
        if(c.rel==ORIGIN||c.rel==CUSTOMER)
            for(int v:nodes[u].peers)tryQ(c,v,u,PEER);
    }
    for(int u=0;u<N;++u)drain(u);
    for(int rk=nr-1;rk>=0;--rk){
        for(int u:ranks[rk]){
            const Route& c=gBest[u];if(!c.exists)continue;
            for(int v:nodes[u].customers)tryQ(c,v,u,PROVIDER);
        }
        if(rk>0)for(int id:ranks[rk-1])drain(id);
    }
    for(int id:ranks[0])drain(id);
}

static char* wi(char* b,int v){
    if(!v){*b++='0';return b;}
    char t[12];int l=0;
    while(v>0){t[l++]='0'+v%10;v/=10;}
    for(int i=l-1;i>=0;--i)*b++=t[i];return b;
}

// Returns 0=ok, 2=io error, 3=cycle
static int doRun(const char* gp,const char* ap,const char* rp,const char* op){
    resetAll();
    loadGraph(gp);
    vector<string> pfxs;
    vector<Seed> seeds=loadAnns(ap,pfxs);
    loadRov(rp);
    if(!buildRanks())return 3;

    int np=(int)pfxs.size();
    vector<vector<Seed>> byP(np);
    for(const Seed& s:seeds)byP[s.pid].push_back(s);

    vector<int> po(np);for(int i=0;i<np;++i)po[i]=i;
    sort(po.begin(),po.end(),[&](int a,int b){return pfxs[a]<pfxs[b];});

    int N=(int)nodes.size();
    vector<int> ao(N);for(int i=0;i<N;++i)ao[i]=i;
    sort(ao.begin(),ao.end(),[](int a,int b){return nodes[a].asn<nodes[b].asn;});

    gBest.resize(N);gRecv.resize(N);
    for(int i=0;i<N;++i){
        int d=(int)(nodes[i].providers.size()+nodes[i].peers.size()+nodes[i].customers.size());
        gRecv[i].reserve(d>0?d:1);
    }

    FILE* out=fopen(op,"w");if(!out)return 2;
    fputs("asn,prefix,as_path\n",out);

    vector<char> lb(1024); // heap buffer - no stack overflow risk in WASM
    for(int pi:po){
        simulate(byP[pi]);
        const string& pfx=pfxs[pi];
        for(int id:ao){
            const Route& r=gBest[id];if(!r.exists)continue;
            size_t need=pfx.size()+r.path.size()*12+32;
            if(lb.size()<need)lb.resize(need+128);
            char* p=lb.data();
            p=wi(p,nodes[id].asn);*p++=',';
            memcpy(p,pfx.data(),pfx.size());p+=pfx.size();*p++=',';
            *p++='"';*p++='(';
            for(size_t i=0;i<r.path.size();++i){if(i){*p++=',';*p++=' ';}p=wi(p,r.path[i]);}
            if(r.path.size()==1)*p++=',';
            *p++=')';*p++='"';*p++='\n';
            fwrite(lb.data(),1,p-lb.data(),out);
        }
    }
    fclose(out);
    return 0;
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
extern "C" {
EMSCRIPTEN_KEEPALIVE
int run_sim(const char* g,const char* a,const char* r,const char* o){return doRun(g,a,r,o);}
}
#else
int main(int argc,char** argv){
    if(argc!=5){fprintf(stderr,"Usage: %s <graph> <anns> <rov> <out>\n",argv[0]);return 1;}
    int rc=doRun(argv[1],argv[2],argv[3],argv[4]);
    if(rc==3)fprintf(stderr,"Cycle detected\n");
    return rc;
}
#endif
