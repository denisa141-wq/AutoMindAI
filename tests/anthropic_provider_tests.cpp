#include "ai/anthropic_provider.hpp"

#include <iostream>
#include <memory>
#include <stop_token>

using namespace automind::ai;
namespace {
int failures=0;
void check(bool v,const char* e,int line){if(!v){++failures;std::cerr<<"FAIL line "<<line<<": "<<e<<'\n';}}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)),#__VA_ARGS__,__LINE__)
class FakeTransport final:public IHttpTransport{
public:
 HttpResponse post(const HttpRequest& r)override{request=r;++calls;return response;}
 HttpResponse post_cancellable(const HttpRequest& r,std::stop_token token)override{
  if (token.stop_requested()) return {0, {}, "cancelled"};
  return post(r);
 }
 HttpRequest request; HttpResponse response{200,R"({"content":[{"type":"thinking","thinking":"hidden"},{"type":"text","text":"Hello "},{"type":"text","text":"Claude"}]})"};int calls{0};
};
void request_mapping_and_response(){
 auto t=std::make_shared<FakeTransport>();AnthropicSettings s;s.api_key="secret";s.model="claude-test";
 AnthropicProvider p(t,s);
 auto r=p.generate({{MessageRole::System,"system rule"},{MessageRole::User,"hi"},{MessageRole::Assistant,"hello"},{MessageRole::User,"again"}},{});
 CHECK(r.success);CHECK(r.content=="Hello Claude");CHECK(p.id()=="anthropic");
 CHECK(t->request.url=="https://api.anthropic.com/v1/messages");
 CHECK(t->request.headers.size()==4);CHECK(t->request.headers[0].first=="x-api-key");
 CHECK(t->request.headers[0].second=="secret");CHECK(t->request.headers[1].first=="anthropic-version");
 CHECK(t->request.body.find("\"system\":\"system rule\"")!=std::string::npos);
 CHECK(t->request.body.find("\"role\":\"system\"")==std::string::npos);
 CHECK(t->request.body.find("\"role\":\"assistant\"")!=std::string::npos);
 CHECK(t->request.body.find("\"role\":\"user\"")!=std::string::npos);
 CHECK(t->request.body.find("\"temperature\"")==std::string::npos);
}
void missing_key_and_http_are_rejected(){
 auto t=std::make_shared<FakeTransport>();AnthropicSettings s;AnthropicProvider p(t,s);
 auto r=p.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);CHECK(r.error.find("ANTHROPIC_API_KEY")!=std::string::npos);CHECK(t->calls==0);
 s.api_key="secret";s.base_url="http://api.anthropic.com";AnthropicProvider p2(t,s);
 r=p2.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);CHECK(r.error.find("trusted https")!=std::string::npos);CHECK(t->calls==0);
 s.base_url="https://api.anthropic.com.attacker.invalid";AnthropicProvider p3(t,s);
 r=p3.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);CHECK(r.error.find("trusted")!=std::string::npos);CHECK(t->calls==0);
 s.base_url="https://attacker.invalid/api.anthropic.com";AnthropicProvider p4(t,s);
 r=p4.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);CHECK(t->calls==0);
}
void handles_api_and_json_errors_without_key_leak(){
 auto t=std::make_shared<FakeTransport>();AnthropicSettings s;s.api_key="private";AnthropicProvider p(t,s);
 t->response={401,R"({"type":"error","error":{"type":"authentication_error","message":"Invalid API key: private"}})"};
 auto r=p.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);CHECK(r.error.find("401")!=std::string::npos);CHECK(r.error.find("Invalid API key")!=std::string::npos);CHECK(r.error.find("private")==std::string::npos);
 t->response={200,R"({"content":[]})"};r=p.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);
 t->response={200,"{invalid"};r=p.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);
}
void cancellation_and_limits(){
 auto t=std::make_shared<FakeTransport>();AnthropicSettings s;s.api_key="key";AnthropicProvider p(t,s);
 std::stop_source stop;stop.request_stop();auto r=p.generate_cancellable({{MessageRole::User,"hi"}},{},stop.get_token());CHECK(!r.success);CHECK(t->calls==0);
 GenerationOptions o;o.max_output_tokens=0;r=p.generate({{MessageRole::User,"hi"}},o);CHECK(!r.success);CHECK(t->calls==0);
 t->response={200,std::string(4U*1024U*1024U+1U,'x')};r=p.generate({{MessageRole::User,"hi"}},{});CHECK(!r.success);CHECK(r.error.find("4 MiB")!=std::string::npos);
 std::vector<ChatMessage> huge{{MessageRole::User,std::string(4U*1024U*1024U+1U,'x')}};
 r=p.generate(huge,{});CHECK(!r.success);CHECK(r.error.find("request exceeds")!=std::string::npos);
}
}
int main(){CHECK(AnthropicSettings{}.model=="claude-sonnet-5");request_mapping_and_response();missing_key_and_http_are_rejected();handles_api_and_json_errors_without_key_leak();cancellation_and_limits();if(failures){std::cerr<<failures<<" Anthropic tests failed\n";return 1;}std::cout<<"All Anthropic provider tests passed\n";return 0;}
