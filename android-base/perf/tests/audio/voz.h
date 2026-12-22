struct Voice{std::vector<float> in,out,pcm;size_t pcm_read=0;double frac=0;bool src_done=false,has_out=false,releasing=false,env_done=false;double rel_ms=0,env_ms=0;float rel_from=0,env_level=0;uint32_t params[4]={};int channels=2,src_ch=2,kind=0;int32_t samples_since_key_on=0,samples_total=0;std::unique_ptr<Reverb> reverb;float comp_env[2]={};double rate=1;std::mt19937 rng{1};int left=1<<30;};
struct Patch{float m[2][2]={},prev[2][2]={};bool prev_valid=false;};
double play_rate(Voice&v){return v.rate;}
bool decode_more(arc_ctx*,std::unique_lock<std::mutex>&,Voice&v){if(v.left<=0)return false;v.left-=1024;std::uniform_real_distribution<float>d(-1,1);for(int i=0;i<2048;i++)v.pcm.push_back(d(v.rng));return true;}
