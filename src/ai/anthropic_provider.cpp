#include "ai/anthropic_provider.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <variant>

namespace automind::ai {
namespace {
struct Json {
    using Array = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> value;
};

void append_utf8(std::string& out, unsigned cp) {
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 63)));
    } else if (cp <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63)));
        out.push_back(static_cast<char>(0x80 | (cp & 63)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 63)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 63)));
        out.push_back(static_cast<char>(0x80 | (cp & 63)));
    }
}

class Parser {
public:
    explicit Parser(const std::string& input) : s_(input) {}
    bool parse(Json& out) {
        if (!value(out, 0)) return false;
        ws();
        return p_ == s_.size();
    }
private:
    void ws() { while (p_ < s_.size() && (s_[p_]==' ' || s_[p_]=='\n' || s_[p_]=='\r' || s_[p_]=='\t')) ++p_; }
    bool take(char c) { ws(); if (p_ >= s_.size() || s_[p_] != c) return false; ++p_; return true; }
    bool string(std::string& out) {
        if (p_ >= s_.size() || s_[p_++] != '"') return false;
        out.clear();
        while (p_ < s_.size()) {
            unsigned char c = static_cast<unsigned char>(s_[p_++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (p_ >= s_.size()) return false;
            const char e = s_[p_++];
            switch (e) {
            case '"': out.push_back('"'); break; case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break; case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break; case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break; case 't': out.push_back('\t'); break;
            case 'u': {
                if (p_ + 4 > s_.size()) return false;
                unsigned cp = 0;
                for (int i=0;i<4;++i) {
                    const char h=s_[p_++]; int d=h>='0'&&h<='9'?h-'0':h>='a'&&h<='f'?h-'a'+10:h>='A'&&h<='F'?h-'A'+10:-1;
                    if (d < 0) return false;
                    cp = (cp << 4) | static_cast<unsigned>(d);
                }
                if (cp>=0xd800 && cp<=0xdbff) {
                    if (p_+6>s_.size() || s_[p_]!='\\' || s_[p_+1]!='u') return false;
                    p_+=2; unsigned low=0;
                    for (int i = 0; i < 4; ++i) {
                        const char h = s_[p_++];
                        const int d = h >= '0' && h <= '9' ? h - '0' :
                            h >= 'a' && h <= 'f' ? h - 'a' + 10 :
                            h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                        if (d < 0) return false;
                        low = (low << 4) | static_cast<unsigned>(d);
                    }
                    if(low<0xdc00 || low>0xdfff) return false;
                    cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
                } else if (cp>=0xdc00 && cp<=0xdfff) return false;
                append_utf8(out,cp); break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool value(Json& out, unsigned depth) {
        if (depth > 64) return false;
        ws();
        if (p_ >= s_.size()) return false;
        if(s_[p_]=='"') { std::string v; if(!string(v))return false; out.value=std::move(v); return true; }
        if(s_[p_]=='{') {
            ++p_; Json::Object o; ws(); if(take('}')){out.value=std::move(o);return true;}
            do { ws(); std::string k; if(!string(k)||!take(':'))return false; Json v; if(!value(v,depth+1))return false; o.emplace_back(std::move(k),std::move(v)); ws(); if(take('}')){out.value=std::move(o);return true;} } while(take(','));
            return false;
        }
        if(s_[p_]=='[') {
            ++p_; Json::Array a; ws(); if(take(']')){out.value=std::move(a);return true;}
            do { Json v; if(!value(v,depth+1))return false; a.push_back(std::move(v)); ws(); if(take(']')){out.value=std::move(a);return true;} } while(take(','));
            return false;
        }
        if(s_.compare(p_,4,"true")==0){p_+=4;out.value=true;return true;}
        if(s_.compare(p_,5,"false")==0){p_+=5;out.value=false;return true;}
        if(s_.compare(p_,4,"null")==0){p_+=4;out.value=nullptr;return true;}
        const auto b=p_; if(s_[p_]=='-')++p_;
        if(p_>=s_.size())return false;
        if(s_[p_]=='0')++p_; else {if(s_[p_]<'1'||s_[p_]>'9')return false;while(p_<s_.size()&&s_[p_]>='0'&&s_[p_]<='9')++p_;}
        if(p_<s_.size()&&s_[p_]=='.'){++p_;auto d=p_;while(p_<s_.size()&&s_[p_]>='0'&&s_[p_]<='9')++p_;if(d==p_)return false;}
        if(p_<s_.size()&&(s_[p_]=='e'||s_[p_]=='E')){++p_;if(p_<s_.size()&&(s_[p_]=='+'||s_[p_]=='-'))++p_;auto d=p_;while(p_<s_.size()&&s_[p_]>='0'&&s_[p_]<='9')++p_;if(d==p_)return false;}
        try { out.value=std::stod(s_.substr(b,p_-b)); } catch (...) { return false; } return true;
    }
    const std::string& s_; std::size_t p_{0};
};

const Json* field(const Json& j, const std::string& key) {
    const auto* o=std::get_if<Json::Object>(&j.value); if(!o)return nullptr;
    for (const auto& item : *o) {
        if (item.first == key) return &item.second;
    }
    return nullptr;
}
std::string escape(const std::string& s) {
    std::ostringstream o;
    for(unsigned char c:s) switch(c) {
    case '"':o<<"\\\"";break; case '\\':o<<"\\\\";break; case '\n':o<<"\\n";break;
    case '\r':o<<"\\r";break; case '\t':o<<"\\t";break; case '\b':o<<"\\b";break;
    case '\f':o<<"\\f";break; default: if(c<0x20)o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<unsigned>(c)<<std::dec;else o<<static_cast<char>(c);
    } return o.str();
}
bool is_trusted_anthropic_url(const std::string& url) {
    constexpr std::string_view scheme="https://";
    if(url.size()<scheme.size() || url.compare(0,scheme.size(),scheme)!=0)
        return false;
    const auto authority_end=url.find_first_of("/?#",scheme.size());
    const auto authority=url.substr(scheme.size(),
        authority_end==std::string::npos?std::string::npos:authority_end-scheme.size());
    std::string normalized=authority;
    std::transform(normalized.begin(),normalized.end(),normalized.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    if(normalized!="api.anthropic.com" && normalized!="api.anthropic.com:443")
        return false;
    if(url.find('?',scheme.size())!=std::string::npos ||
       url.find('#',scheme.size())!=std::string::npos)
        return false;
    return true;
}
std::string endpoint(std::string base) {
    while(!base.empty()&&base.back()=='/')base.pop_back();
    constexpr std::string_view suffix="/v1/messages";
    if(base.size()>=suffix.size()&&base.compare(base.size()-suffix.size(),suffix.size(),suffix)==0)return base;
    if(base.size()>=3&&base.compare(base.size()-3,3,"/v1")==0)return base+"/messages";
    return base+"/v1/messages";
}
bool extract_text(const std::string& body,std::string& result) {
    Json root; if(!Parser(body).parse(root))return false;
    const auto* content=field(root,"content"); const auto* blocks=content?std::get_if<Json::Array>(&content->value):nullptr;
    if(!blocks)return false;
    result.clear();
    for(const auto& block:*blocks) {
        const auto* type=field(block,"type"); const auto* text=field(block,"text");
        const auto* t=type?std::get_if<std::string>(&type->value):nullptr;
        const auto* v=text?std::get_if<std::string>(&text->value):nullptr;
        if(t&&*t=="text"&&v)result+=*v;
    }
    return !result.empty();
}
std::string api_error(const std::string& body) {
    Json root; if(!Parser(body).parse(root))return {};
    const auto* err=field(root,"error"); const auto* msg=err?field(*err,"message"):nullptr;
    const auto* value=msg?std::get_if<std::string>(&msg->value):nullptr;
    return value?*value:std::string{};
}
} // namespace

AnthropicProvider::AnthropicProvider(std::shared_ptr<IHttpTransport> transport, AnthropicSettings settings)
    : transport_(std::move(transport)), settings_(std::move(settings)) {
    if(!transport_)throw std::invalid_argument("HTTP transport is required");
    if(settings_.base_url.empty())throw std::invalid_argument("Anthropic API base URL is required");
    if(settings_.model.empty())throw std::invalid_argument("Anthropic model name is required");
    if(settings_.api_version.empty())throw std::invalid_argument("Anthropic API version is required");
    if(settings_.timeout.count()<=0)settings_.timeout=std::chrono::milliseconds{30000};
}
std::string_view AnthropicProvider::id() const noexcept { return "anthropic"; }
GenerationResult AnthropicProvider::generate(const std::vector<ChatMessage>& messages,const GenerationOptions& options) {
    return generate_cancellable(messages,options,{});
}
GenerationResult AnthropicProvider::generate_cancellable(const std::vector<ChatMessage>& messages,
    const GenerationOptions& options,std::stop_token cancellation) {
    if(cancellation.stop_requested())return {false,{},"Generation cancelled"};
    if(!is_trusted_anthropic_url(settings_.base_url))
        return {false,{},"Anthropic API endpoint must use the trusted https://api.anthropic.com host"};
    if(settings_.api_key.empty())return {false,{},"ANTHROPIC_API_KEY is not configured"};
    if(messages.empty())return {false,{},"At least one chat message is required"};
    if(options.max_output_tokens==0||options.max_output_tokens>131072)return {false,{},"Generation token limit is outside supported limits"};

    std::string system;
    std::ostringstream body;
    body<<"{\"model\":\""<<escape(settings_.model)<<"\",\"max_tokens\":"<<options.max_output_tokens;
    bool firstMessage=true;
    body<<",\"messages\":[";
    for(const auto& message:messages) {
        if(message.role==MessageRole::System) {
            if(!system.empty())system+='\n';
            system+=message.content;
            continue;
        }
        if(!firstMessage)body<<',';
        body<<"{\"role\":\""<<(message.role==MessageRole::Assistant?"assistant":"user")
            <<"\",\"content\":\""<<escape(message.content)<<"\"}";
        firstMessage=false;
    }
    if(firstMessage)return {false,{},"At least one user or assistant message is required"};
    body<<']';
    if(!system.empty())body<<",\"system\":\""<<escape(system)<<"\"";
    body<<'}';

    HttpRequest request;
    request.url=endpoint(settings_.base_url);
    request.timeout=settings_.timeout;
    request.headers={{"x-api-key",settings_.api_key},{"anthropic-version",settings_.api_version},
                     {"Content-Type","application/json"},{"Accept","application/json"}};
    request.body=body.str();
    if(request.body.size()>4U*1024U*1024U)
        return {false,{},"Anthropic request exceeds the 4 MiB safety limit"};
    // The current Messages API version rejects sampling parameters; temperature is
    // intentionally omitted instead of forwarding GenerationOptions::temperature.
    const auto response=transport_->post_cancellable(request,cancellation);
    if(cancellation.stop_requested())return {false,{},"Generation cancelled"};
    if(response.body.size()>4U*1024U*1024U)return {false,{},"Anthropic response exceeds the 4 MiB safety limit"};
    if(response.status_code==0)return {false,{},response.transport_error.empty()?"Anthropic transport failed":response.transport_error};
    if(response.status_code<200||response.status_code>=300) {
        auto error=api_error(response.body); if(error.empty())error="HTTP request failed";
        if(!settings_.api_key.empty()) {
            std::size_t key_position=0;
            while((key_position=error.find(settings_.api_key,key_position))!=std::string::npos) {
                error.replace(key_position,settings_.api_key.size(),"[redacted]");
                key_position+=10;
            }
        }
        return {false,{},"Anthropic API error (HTTP "+std::to_string(response.status_code)+"): "+error};
    }
    std::string answer;
    if(!extract_text(response.body,answer))return {false,{},"Anthropic API returned invalid JSON or no text content block"};
    return {true,std::move(answer),{}};
}
} // namespace automind::ai
