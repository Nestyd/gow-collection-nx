using clk=std::chrono::steady_clock; double T[4][2]={}; float worst[4]={}; std::mt19937 R(7);
float U(float a,float b){return std::uniform_real_distribution<float>(a,b)(R);}
static size_t distintas=0;
void cmp(int k,const std::vector<float>&a,const std::vector<float>&b){
 if(a.size()!=b.size())distintas++; else if(!a.empty()&&memcmp(a.data(),b.data(),a.size()*sizeof(float)))distintas++;
 for(size_t i=0;i<a.size();i++)worst[k]=std::max(worst[k],std::fabs(a[i]-b[i]));}
template<class F>void med(int k,int f,F fn){FAST=f;auto t=clk::now();fn();T[k][f]+=std::chrono::duration<double>(clk::now()-t).count();}
int main(){int fin=0;std::mutex mm;std::unique_lock<std::mutex> lk(mm);
 for(int it=0;it<400;it++){Voice v[2];uint32_t q=4096;for(int i=0;i<200;i+=4)wr(q+i,0);
  if(it%3){wr(q,kEnvelopeId);int np=R()%5;for(int i=0;i<4;i++){wr(q+8+12*i,R()%60);wf(q+12+12*i,U(0,1));wr(q+16+12*i,R()%2);}wr(q+56,R()%50);wr(q+60,np);}
  double rate=it%5==0?1.0:U(.3,2.2);int left=it%4==0?(int)(R()%9000):1<<30;for(auto&x:v){x.params[1]=q;x.rate=rate;x.left=left;x.rng.seed(it);}
  int rel=R()%40;for(int g=0;g<40;g++){bool r[2];if(g==rel)for(auto&x:v)x.releasing=true,x.rel_from=x.env_level;
   for(int k=0;k<2;k++)med(0,k,[&]{r[k]=render_source(nullptr,lk,v[k]);});cmp(0,v[0].out,v[1].out);
   if(r[0]!=r[1]||v[0].env_done!=v[1].env_done||std::fabs(v[0].frac-v[1].frac)>1e-9||v[0].samples_total!=v[1].samples_total||v[0].env_level!=v[1].env_level){printf("FALLO estado fuente it %d g %d fin %d/%d total %d/%d\n",it,g,r[0],r[1],v[0].samples_total,v[1].samples_total);return 1;}
   fin+=r[0];if(r[0])break;}}
 for(int it=0;it<12;it++){Voice v[2];uint32_t q=8192;wr(q,0x01015CE7);wf(q+8,U(-2000,0));wf(q+12,U(-3000,0));wf(q+16,U(.2,6));wf(q+20,U(.1,1.5));wf(q+24,U(-2000,500));wf(q+28,it%4==0?.3f:U(0,.3));wf(q+32,U(-1000,500));wf(q+36,it%4==0?.1f:U(0,.1));wf(q+72,U(-9000,0));for(auto&x:v)x.params[1]=q;
  for(int g=0;g<300;g++){std::vector<float> in(1024);for(auto&x:in)x=g<200?U(-1,1):0;for(int k=0;k<2;k++){v[k].in=in;med(1,k,[&]{run_reverb(v[k]);});}cmp(1,v[0].out,v[1].out);}}
 for(int it=0;it<40;it++){Voice v[2];uint32_t q=12288;wr(q,it%2?0x01015CE1:0);wf(q+8,U(1,8));wf(q+12,U(-20,0));wf(q+16,U(.1,20));wf(q+20,U(5,200));wf(q+24,U(0,6));wr(q+28,it%4==1);for(auto&x:v)x.params[1]=q;
  for(int g=0;g<60;g++){std::vector<float> in(1024);float a=U(0,2);for(auto&x:in)x=U(-a,a);for(int k=0;k<2;k++){v[k].in=in;med(2,k,[&]{run_compressor(v[k]);});}cmp(2,v[0].out,v[1].out);}}
 for(int it=0;it<300;it++){Voice s,d[2];Patch p[2];s.channels=1+it%2;for(auto&x:d)x.channels=1+(it/2)%2;s.out.resize(1024);
  for(int g=0;g<30;g++){for(auto&x:s.out)x=U(-1,1);float m[2][2];bool z=R()%3==0;for(auto&r:m)for(auto&x:r)x=z?0:U(0,1);for(int k=0;k<2;k++){memcpy(p[k].m,m,sizeof m);med(3,k,[&]{mix_into(d[k],s,p[k]);});}cmp(3,d[0].in,d[1].in);}}
 const char*n[]={"fuentes","reverb","compresor","mezcla"};for(int k=0;k<4;k++)printf("%-10s dif. maxima %.2e | %.1f -> %.1f ms (x%.1f)\n",n[k],worst[k],T[k][0]*1e3,T[k][1]*1e3,T[k][0]/T[k][1]);
 printf("voces que terminan, probadas: %d\n",fin);
 printf("bloques con algun bit distinto: %zu\n",distintas); return distintas?1:0;}
