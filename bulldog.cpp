// A self-contained CPU ray tracer. All geometry and animation are authored in C++.
#include "gait.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

constexpr double pi = 3.141592653589793;
struct V {
    double x=0,y=0,z=0;
    V operator+(V b) const { return {x+b.x,y+b.y,z+b.z}; }
    V operator-(V b) const { return {x-b.x,y-b.y,z-b.z}; }
    V operator-() const { return {-x,-y,-z}; }
    V operator*(double b) const { return {x*b,y*b,z*b}; }
    V operator/(double b) const { return *this*(1/b); }
    V operator*(V b) const { return {x*b.x,y*b.y,z*b.z}; }
    double at(int a) const { return a==0?x:(a==1?y:z); }
};
double dot(V a,V b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
V cross(V a,V b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
double length(V a) { return std::sqrt(dot(a,a)); }
V unit(V a) { return a/std::max(1e-12,length(a)); }
V mix(V a,V b,double t) { return a*(1-t)+b*t; }
V minimum(V a,V b) { return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)}; }
V maximum(V a,V b) { return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}; }
struct RNG {
    uint32_t s;
    double next() { s ^= s<<13; s ^= s>>17; s ^= s<<5; return (s+0.5)/4294967296.0; }
};
struct Basis {
    V x{1,0,0},y{0,1,0},z{0,0,1};
    V apply(V p) const { return x*p.x+y*p.y+z*p.z; }
    V inverse(V p) const { return {dot(p,x),dot(p,y),dot(p,z)}; }
};
Basis rotate(double yaw,double roll) {
    const double c=std::cos(yaw),s=std::sin(yaw),a=std::cos(roll),b=std::sin(roll);
    return {{c*a,b,-s*a},{-c*b,a,s*b},{s,0,c}};
}
struct Material { V color; double gloss=0.04; double rough=0.5; bool fur=true; };
struct Ray { V o,d; };
struct Box {
    V lo{1e10,1e10,1e10},hi{-1e10,-1e10,-1e10};
    void add(Box b) { lo=minimum(lo,b.lo);hi=maximum(hi,b.hi); }
    bool hit(Ray r,double limit) const {
        double near=0.0001,far=limit;
        for(int a=0;a<3;++a) {
            double d=r.d.at(a),o=r.o.at(a);
            if(std::abs(d)<1e-12) { if(o<lo.at(a)||o>hi.at(a)) return false; continue; }
            double t0=(lo.at(a)-o)/d,t1=(hi.at(a)-o)/d;
            if(t0>t1) std::swap(t0,t1);
            near=std::max(near,t0);far=std::min(far,t1);
            if(near>far) return false;
        }
        return true;
    }
};
struct Shape {
    V center,scale; Basis basis; Material mat;
    std::vector<int> neighbors;
    Box bounds() const {
        V e{length({basis.x.x*scale.x,basis.y.x*scale.y,basis.z.x*scale.z}),
            length({basis.x.y*scale.x,basis.y.y*scale.y,basis.z.y*scale.z}),
            length({basis.x.z*scale.x,basis.y.z*scale.y,basis.z.z*scale.z})};
        return {center-e,center+e};
    }
    bool hit(Ray r,double& t) const {
        V a=basis.inverse(r.o-center),b=basis.inverse(r.d);
        a={a.x/scale.x,a.y/scale.y,a.z/scale.z};
        b={b.x/scale.x,b.y/scale.y,b.z/scale.z};
        double aa=dot(b,b),ab=dot(a,b),disc=ab*ab-aa*(dot(a,a)-1);
        if(disc<0) return false;
        double root=(-ab-std::sqrt(disc))/aa;
        if(root<0.0002) root=(-ab+std::sqrt(disc))/aa;
        if(root<0.0002||root>=t) return false;
        t=root;return true;
    }
    V normal(V p) const {
        V a=basis.inverse(p-center);
        return unit(basis.apply({a.x/(scale.x*scale.x),a.y/(scale.y*scale.y),a.z/(scale.z*scale.z)}));
    }
};
struct Node { Box box; int left=-1,right=-1,begin=0,end=0; };
struct Scene {
    std::vector<Shape> shapes;
    std::vector<int> order;
    std::vector<Node> nodes;
    void ell(V c,V s,Material m,Basis b={}) { shapes.push_back({c,s,b,m,{}}); }
    void bone(V a,V b,double radius,Material m) {
        V y=unit(b-a),x=unit(cross(y,{0,0,1}));
        if(length(x)<0.1) x={1,0,0};
        ell((a+b)*0.5,{radius,length(b-a)*0.5+radius,radius},m,{x,y,cross(x,y)});
    }
    int build(int begin,int end) {
        int n=static_cast<int>(nodes.size());nodes.emplace_back();
        Box box;for(int i=begin;i<end;++i) box.add(shapes[order[i]].bounds());
        nodes[n].box=box;nodes[n].begin=begin;nodes[n].end=end;
        if(end-begin>4) {
            V e=box.hi-box.lo;int axis=e.x>e.y?0:1;if(e.z>e.at(axis))axis=2;
            int mid=(begin+end)/2;
            std::nth_element(order.begin()+begin,order.begin()+mid,order.begin()+end,[&](int a,int b){return shapes[a].center.at(axis)<shapes[b].center.at(axis);});
            int l=build(begin,mid),r=build(mid,end);nodes[n].left=l;nodes[n].right=r;
        }
        return n;
    }
    void finish() {
        for(size_t i=0;i<shapes.size();++i) {
            order.push_back(static_cast<int>(i));
            const auto& a=shapes[i];
            if(!a.mat.fur)continue;
            for(size_t j=0;j<shapes.size();++j) {
                const auto& b=shapes[j];
                if(i==j||!b.mat.fur||length(a.mat.color-b.mat.color)>0.29)continue;
                if(std::min({a.scale.x,a.scale.y,a.scale.z,b.scale.x,b.scale.y,b.scale.z})<0.09)continue;
                Box ab=a.bounds(),bb=b.bounds();
                if(ab.lo.x<bb.hi.x+0.10&&ab.hi.x>bb.lo.x-0.10&&
                   ab.lo.y<bb.hi.y+0.10&&ab.hi.y>bb.lo.y-0.10&&
                   ab.lo.z<bb.hi.z+0.10&&ab.hi.z>bb.lo.z-0.10)
                    shapes[i].neighbors.push_back(static_cast<int>(j));
            }
        }
        build(0,static_cast<int>(order.size()));
    }
    V smoothNormal(int id,V p) const {
        const Shape& shape=shapes[id];V normal=shape.normal(p);
        for(int j:shape.neighbors) {
            const Shape& b=shapes[j];V q=b.basis.inverse(p-b.center);
            V scaled{q.x/b.scale.x,q.y/b.scale.y,q.z/b.scale.z};
            double k=length(scaled);
            double distance=(k-1)*std::min({b.scale.x,b.scale.y,b.scale.z});
            if(distance>=0&&distance<0.10) {
                double weight=1-distance/0.10;
                normal=normal+b.normal(p)*(weight*weight);
            }
        }
        return unit(normal);
    }
    int intersect(Ray r,double& t) const {
        int found=-1;std::array<int,128> stack{};int size=1;stack[0]=0;
        while(size) {
            const Node& n=nodes[stack[--size]];
            if(!n.box.hit(r,t))continue;
            if(n.left<0) { for(int j=n.begin;j<n.end;++j)if(shapes[order[j]].hit(r,t))found=order[j]; }
            else {stack[size++]=n.left;stack[size++]=n.right;}
        }
        return found;
    }
    bool blocked(Ray r,double distance) const { return intersect(r,distance)>=0; }
};

Scene dog(double t) {
    Scene s;
    Material fawn{{0.48,0.285,0.135}},light{{0.65,0.43,0.24}},cream{{0.78,0.70,0.55}};
    Material mask{{0.046,0.035,0.029}},muzzle{{0.078,0.059,0.047}},fold{{0.105,0.073,0.047}};
    Material pink{{0.25,0.11,0.093}},nose{{0.016,0.013,0.012},0.28,0.25,false};
    Material eye{{0.009,0.006,0.004},0.72,0.065,false},iris{{0.11,0.049,0.016},0.5,0.12,false};
    Material black{{0.005,0.004,0.003},0.04,0.7,false},tongue{{0.49,0.16,0.19},0.12,0.38,false};
    const auto motion=animation::walk(t);
    double phase=motion.cycles*2*pi;
    double bob=0.025*motion.activity*std::cos(2*phase)+0.008*std::sin(t*3.8);
    double shift=motion.bodyZ;
    auto body=[&](V c,V r,Material m,Basis b=Basis{}){c.y+=bob;c.z+=shift;s.ell(c,r,m,b);};
    body({0,0.97,-0.42},{0.48,0.51,0.84},fawn);
    body({0,1.06,0.12},{0.50,0.55,0.51},fawn);
    body({0,0.96,0.43},{0.36,0.46,0.19},cream);
    body({0,1.37,0.42},{0.41,0.40,0.40},fawn);
    for(int side:{-1,1}) {
        for(int front:{0,1}) {
            double offset=((side==1) != (front==0)) ? 0.5 : 0.0;
            const auto foot=animation::paw(motion.cycles,offset);
            double swing=foot.worldZ-shift;
            double lift=foot.lift;
            double x=side*(front?0.34:0.35),z=(front?0.22:-0.94)+shift;
            V shoulder{x,front?0.85+bob:0.81+bob,z};
            V ankle{x,0.22+lift,z+swing};
            V knee{x+side*0.025,0.48+lift*0.4,z+swing*0.32+(front?0:-0.08)};
            s.bone(shoulder,knee,front?0.174:0.20,fawn);
            s.bone(knee,ankle,0.12,light);
            s.ell({x,0.125+lift,z+swing+0.07},{0.167,0.125,0.23},light);
            for(int toe=-1;toe<=1;++toe) {
                s.ell({x+toe*0.088,0.105+lift,z+swing+0.205},{0.057,0.073,0.09},fawn);
                s.ell({x+toe*0.088,0.071+lift,z+swing+0.269},{0.024,0.023,0.042},nose);
            }
        }
    }
    // The short screw tail sits high on the rump.
    body({0.04+0.035*std::sin(t*12),1.16,-1.22},{0.115,0.12,0.20},fawn,rotate(0.3*std::sin(t*12),0));
    double tilt=0.13*std::sin(t*1.1)*std::clamp((t-3.8),0.0,1.0);
    Basis head=rotate(0.10*std::sin(t*1.3),tilt);
    V origin{0,1.50+bob,0.55+shift};
    auto h=[&](V c,V r,Material m,Basis local=Basis{}) {
        Basis b{head.apply(local.x),head.apply(local.y),head.apply(local.z)};
        s.ell(origin+head.apply(c),r,m,b);
    };
    h({0,0.04,0},{0.48,0.44,0.40},fawn);
    h({0,-0.20,0.24},{0.395,0.255,0.31},mask);
    // Broad, rounded bat ears, with a dark rim and recessed pink interior.
    for(int side:{-1,1}) {
        double twitch=0.035*std::sin(t*4+side)*std::pow(std::max(0.0,std::sin(t*1.6)),8);
        Basis ear=rotate(0,side*(-0.16+twitch));
        h({side*0.34,0.48,-0.04},{0.205,0.34,0.108},fawn,ear);
        h({side*0.345,0.50,0.039},{0.151,0.26,0.052},fold,ear);
        h({side*0.345,0.52,0.073},{0.115,0.205,0.025},pink,ear);

        h({side*0.265,0.015,0.295},{0.175,0.166,0.115},mask);
        double blink=std::pow(std::max(0.0,std::cos((t-1.35)*2*pi/3.15)),80);
        double opening=std::max(0.008,0.080*(1-blink));
        h({side*0.269,0.032,0.384},{0.088,opening,0.047},iris);
        h({side*0.262,0.033,0.417},{0.055,opening*0.87,0.023},eye);
        h({side*0.257,0.142,0.312},{0.17,0.059,0.106},fawn,rotate(0,side*0.13));
        h({side*0.19,-0.15,0.405},{0.205,0.155,0.17},muzzle);
        h({side*0.24,-0.23,0.39},{0.16,0.15,0.12},mask);
        // Subtle cheek folds, not outlines drawn on the image.
        h({side*0.385,-0.08,0.20},{0.052,0.17,0.10},fold,rotate(0,side*-0.24));
        for(int i=0;i<5;++i) {
            double xx=side*(0.12+0.053*(i%3)),yy=-0.13-0.048*(i/3);
            h({xx,yy,0.557-0.03*(i%3)},{0.008,0.007,0.004},nose);
        }
    }
    h({0,-0.01,0.351},{0.105,0.106,0.052},fold);
    h({0,-0.075,0.532},{0.156,0.099,0.084},nose);
    for(int side:{-1,1})h({side*0.078,-0.078,0.603},{0.040,0.025,0.012},black,rotate(0,side*0.22));
    double pant=0.5+0.5*std::sin(t*7);
    h({0,-0.312,0.382},{0.205,0.065+0.017*pant,0.13},black);
    h({0,-0.354-0.014*pant,0.425},{0.089,0.032,0.116},tongue);
    h({0,-0.383-0.014*pant,0.32},{0.22,0.059,0.14},muzzle);
    s.finish();return s;
}

V shade(const Scene& s,Ray ray,RNG& rng) {
    double t=100;int id=s.intersect(ray,t);
    bool floor=false;
    if(ray.d.y<-1e-8) {double tf=-ray.o.y/ray.d.y;if(tf>0&&tf<t){t=tf;id=-1;floor=true;}}
    if(id<0&&!floor)return {0.73,0.69,0.61};
    V p=ray.o+ray.d*t,n=floor?V{0,1,0}:s.smoothNormal(id,p);
    Material m=floor?Material{{0.62,0.57,0.48},0.02,0.8,false}:s.shapes[id].mat;
    if(m.fur) {
        // Fine directional pigment and normal variation imitate a short coat.
        V local=s.shapes[id].basis.inverse(p-s.shapes[id].center);
        double grain=std::sin(local.x*727+std::sin(local.y*119)*3)*std::sin(local.z*641+local.y*83);
        double stripe=std::sin(local.x*180+std::sin(local.z*19)*4+local.y*46);
        m.color=m.color*(0.94+0.055*grain+0.025*stripe);
        n=unit(n+V{std::sin(p.x*801+p.z*73),std::sin(p.z*641),std::cos(p.x*347+p.y*791)}*0.027);
    }
    if(floor) {
        double speck=std::sin(p.x*120)*std::sin(p.z*133);
        m.color=m.color*(1+0.007*speck);
    }
    V tangent=unit(cross(n,std::abs(n.y)<0.9?V{0,1,0}:V{1,0,0})),bitangent=cross(n,tangent);
    double u=rng.next(),a=2*pi*rng.next();
    V aoDir=tangent*(std::sqrt(u)*std::cos(a))+bitangent*(std::sqrt(u)*std::sin(a))+n*std::sqrt(1-u);
    double ambient=s.blocked({p+n*0.0015,aoDir},floor?1.6:0.38)?0.40:1.0;
    V result=m.color*(0.25*ambient);
    const std::array<V,2> lights={V{-3.5,6,4.5},V{4,3,-2}};
    const std::array<V,2> colors={V{1.12,1.02,0.86},V{0.38,0.44,0.56}};
    for(int i=0;i<2;++i) {
        double angle=2*pi*rng.next(),radius=std::sqrt(rng.next())*(i==0?1.5:1.2);
        V lpos=lights[i]+V{radius*std::cos(angle),0,radius*std::sin(angle)};
        V delta=lpos-p,l=unit(delta);double cosine=std::max(0.0,dot(n,l));
        if(cosine==0||s.blocked({p+n*0.0015,l},length(delta)))continue;
        V half=unit(l-ray.d);
        double exponent=std::max(2.0,2/(m.rough*m.rough)-2);
        double spec=m.gloss*std::pow(std::max(0.0,dot(n,half)),exponent)*(exponent+2)/18;
        result=result+(m.color*cosine+V{spec,spec,spec})*colors[i];
    }
    // Rectangular softbox reflections keep the corneas wet and legible.
    if(!floor&&m.gloss>0.4) {
        V reflected=ray.d-n*(2*dot(ray.d,n));
        if(reflected.y>0.35&&reflected.z>0.1&&reflected.x<0.25)
            result=result+V{0.28,0.28,0.27}*m.gloss;
    }
    if(floor)result=mix(result,{0.73,0.69,0.61},1-std::exp(-t*t/600));
    return result;
}

struct Options {
    int width=960,height=540,fps=24,samples=6;
    double seconds=8,time=0;
    std::string output="output/frames";
    bool still=false;
};
int integer(const char* text,int lo,int hi) {
    std::string s(text);size_t used=0;int value=std::stoi(s,&used);
    if(used!=s.size()||value<lo||value>hi)throw std::runtime_error("integer option out of range");
    return value;
}
double real(const char* text,double lo,double hi) {
    std::string s(text);size_t used=0;double v=std::stod(s,&used);
    if(used!=s.size()||!std::isfinite(v)||v<lo||v>hi)throw std::runtime_error("numeric option out of range");
    return v;
}
int main(int argc,char** argv) {
    try {
        Options o;
        for(int i=1;i<argc;++i) {
            std::string k=argv[i];
            if(k=="--help") {std::cout<<"bulldog_render [--output DIR] [--width 960] [--height 540] [--fps 24]\n"
                "               [--seconds 8] [--samples 6] [--still SECONDS]\n"
                "Writes deterministic P6 PPM frames; encode them with FFmpeg.\n";return 0;}
            if(i+1==argc)throw std::runtime_error("missing value for "+k);
            const char* v=argv[++i];
            if(k=="--output")o.output=v;
            else if(k=="--width")o.width=integer(v,32,3840);
            else if(k=="--height")o.height=integer(v,32,2160);
            else if(k=="--fps")o.fps=integer(v,1,120);
            else if(k=="--samples")o.samples=integer(v,1,256);
            else if(k=="--seconds")o.seconds=real(v,0.01,120);
            else if(k=="--still"){o.time=real(v,0,120);o.still=true;}
            else throw std::runtime_error("unknown option: "+k);
        }
        std::filesystem::create_directories(o.output);
        int frames=o.still?1:static_cast<int>(std::ceil(o.seconds*o.fps));
        unsigned workers=std::clamp(std::thread::hardware_concurrency(),1u,16u);
        V camera{3.5,2.4,5.6},target{0,1.21,-0.10};
        V forward=unit(target-camera),right=unit(cross(forward,{0,1,0})),up=cross(right,forward);
        const double scale=std::tan(34*pi/360),aspect=double(o.width)/o.height;
        std::vector<unsigned char> pixels(static_cast<size_t>(o.width)*o.height*3);
        for(int f=0;f<frames;++f) {
            double time=o.still?o.time:double(f)/o.fps;Scene scene=dog(time);
            std::atomic<int> row{0};std::vector<std::thread> pool;
            for(unsigned w=0;w<workers;++w)pool.emplace_back([&] {
                int y;
                while((y=row.fetch_add(1))<o.height)for(int x=0;x<o.width;++x) {
                    // Fixed pixel seeds prevent time-varying noise in the animation.
                    RNG rng{static_cast<uint32_t>((y*o.width+x+1)*9781u+6271u)};V color;
                    for(int sample=0;sample<o.samples;++sample) {
                        double dx=(2*(x+rng.next())/o.width-1)*aspect*scale;
                        double dy=(1-2*(y+rng.next())/o.height)*scale;
                        color=color+shade(scene,{camera,unit(forward+right*dx+up*dy)},rng);
                    }
                    color=color/double(o.samples);
                    double vignette=1-0.075*(std::pow((2.0*x/o.width-1),2)+std::pow((2.0*y/o.height-1),2));
                    size_t at=(static_cast<size_t>(y)*o.width+x)*3;
                    for(int c=0;c<3;++c) {
                        double linear=std::max(0.0,color.at(c)*vignette);
                        double mapped=std::clamp((linear*(2.51*linear+0.03))/(linear*(2.43*linear+0.59)+0.14),0.0,1.0);
                        pixels[at+c]=static_cast<unsigned char>(255*std::pow(mapped,1/2.2)+0.5);
                    }
                }
            });
            for(auto& worker:pool)worker.join();
            std::string number=std::to_string(f);number=std::string(5-number.size(),'0')+number;
            std::filesystem::path path=std::filesystem::path(o.output)/("frame_"+number+".ppm");
            std::ofstream file(path,std::ios::binary);
            file<<"P6\n"<<o.width<<' '<<o.height<<"\n255\n";
            file.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));
            if(!file)throw std::runtime_error("cannot write "+path.string());
            if(f%8==0||f+1==frames)std::cout<<"Rendered "<<f+1<<'/'<<frames<<" frames\n"<<std::flush;
        }
    } catch(const std::exception& e) {std::cerr<<"bulldog_render: "<<e.what()<<'\n';return 1;}
}
