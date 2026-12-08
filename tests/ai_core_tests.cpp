#include "ai/conversation_engine.hpp"
#include <iostream>
#include <chrono>
#include <future>
#include <thread>
#include <memory>
#include <stdexcept>
using namespace automind::ai;
namespace {
int failures=0;
void check(bool v,const char* e,int line){if(!v){++failures;std::cerr<<"FAIL line "<<line<<": "<<e<<'\n';}}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)),#__VA_ARGS__,__LINE__)
class BlockingProvider final:public IModelProvider{
public:
 BlockingProvider(std::shared_ptr<std::promise<void>> entered,std::shared_future<void> release)
  :entered_(std::move(entered)),release_(std::move(release)){}
 std::string_view id()const noexcept override{return "blocking";}
 GenerationResult generate(const std::vector<ChatMessage>&,const GenerationOptions&)override{
  entered_->set_value();
  release_.wait();
  return {true,"released response",{}};
 }
private:
 std::shared_ptr<std::promise<void>> entered_;
 std::shared_future<void> release_;
};
class FakeProvider final:public IModelProvider{
public:
 std::string_view id()const noexcept override{return "fake";}
 GenerationResult generate(const std::vector<ChatMessage>& m,const GenerationOptions& o)override{
  last=m; options=o; ++calls; if(throws)throw std::runtime_error("test exception");
  if(fail) return {false,{},"simulated failure"};
  return {true,"Test answer",{}};
 }
 std::vector<ChatMessage> last; GenerationOptions options; int calls=0; bool fail=false; bool throws=false;
};
void success_context(){auto p=std::make_shared<FakeProvider>();ConversationSettings s;s.system_prompt="General assistant";ConversationEngine e(p,s);auto r=e.send("Hello");CHECK(r.success);CHECK(r.answer=="Test answer");CHECK(e.provider_id()=="fake");CHECK(p->last.size()==2);CHECK(p->last[0].role==MessageRole::System);CHECK(e.history().size()==2);}
void empty_rejected(){auto p=std::make_shared<FakeProvider>();ConversationEngine e(p);auto r=e.send("");CHECK(!r.success);CHECK(e.history().empty());CHECK(p->calls==0);}
void failure_rolls_back(){auto p=std::make_shared<FakeProvider>();p->fail=true;ConversationEngine e(p);auto r=e.send("Hi");CHECK(!r.success);CHECK(e.history().empty());}
void exception_caught(){auto p=std::make_shared<FakeProvider>();p->throws=true;ConversationEngine e(p);auto r=e.send("Hi");CHECK(!r.success);CHECK(r.error.find("test exception")!=std::string::npos);CHECK(e.history().empty());}
void bounded_history(){auto p=std::make_shared<FakeProvider>();ConversationSettings s;s.max_history_messages=3;ConversationEngine e(p,s);CHECK(e.send("one").success);CHECK(e.send("two").success);CHECK(e.history().size()==3);e.reset();CHECK(e.history().empty());}
void failed_turn_preserves_trimmed_history(){
 auto p=std::make_shared<FakeProvider>();
 ConversationSettings s;s.max_history_messages=2;
 ConversationEngine e(p,s);
 CHECK(e.send("first").success);
 auto before=e.history();
 p->fail=true;
 auto failed=e.send("second");
 CHECK(!failed.success);
 auto after=e.history();
 CHECK(after.size()==before.size());
 CHECK(after[0].content==before[0].content);
 CHECK(after[1].content==before[1].content);
}
void options_sanitized(){auto p=std::make_shared<FakeProvider>();ConversationSettings s;s.generation.temperature=9;s.generation.max_output_tokens=0;ConversationEngine e(p,s);CHECK(e.send("Hi").success);CHECK(p->options.temperature==0.7);CHECK(p->options.max_output_tokens==2048);}

void restore_history_round_trip(){
 auto p=std::make_shared<FakeProvider>();
 ConversationSettings s;s.system_prompt="General assistant";s.max_history_messages=4;
 ConversationEngine e(p,s);
 std::vector<ChatMessage> saved{
  {MessageRole::User,"previous question"},
  {MessageRole::Assistant,"previous answer"}
 };
 auto restored=e.restore_history(saved);
 CHECK(restored.success);
 CHECK(e.history().size()==2);
 CHECK(e.send("next question").success);
 CHECK(p->last.size()==4);
 CHECK(p->last[1].content=="previous question");
 CHECK(p->last[2].content=="previous answer");
 CHECK(p->last[3].content=="next question");
}
void restore_history_rejects_invalid_data(){
 auto p=std::make_shared<FakeProvider>();
 ConversationEngine e(p);
 CHECK(e.send("keep this turn").success);
 const auto before=e.history();
 auto system=e.restore_history({{MessageRole::System,"untrusted system prompt"}});
 CHECK(!system.success);
 CHECK(e.history().size()==before.size());
 auto empty=e.restore_history({{MessageRole::User,""}});
 CHECK(!empty.success);
 CHECK(e.history().size()==before.size());
}
void conversation_engine_routes_modes() {
 auto p=std::make_shared<FakeProvider>();
 ConversationSettings settings;
 settings.system_prompt="Base assistant";
 ConversationEngine e(p,settings);
 CHECK(e.send("Привет, как дела?").success);
 CHECK(e.interaction_mode()==InteractionMode::Social);
 CHECK(p->last.front().content.find("личное социальное общение")!=std::string::npos);
 CHECK(e.send("Проверь двигатель и ошибки ЭБУ").success);
 CHECK(e.interaction_mode()==InteractionMode::Diagnostics);
 CHECK(p->last.front().content.find("автомобильная диагностика")!=std::string::npos);
 CHECK(e.send("Помоги исправить код и тесты").success);
 CHECK(e.interaction_mode()==InteractionMode::Programming);
 CHECK(p->last.front().content.find("программирование AutoMindAI")!=std::string::npos);
}
void manual_mode_override_and_auto_resume() {
 auto p=std::make_shared<FakeProvider>();
 ConversationEngine e(p);
 e.set_interaction_mode(InteractionMode::Programming);
 CHECK(!e.automatic_interaction_mode());
 CHECK(e.send("Проверь двигатель").success);
 CHECK(e.interaction_mode()==InteractionMode::Programming);
 CHECK(p->last.front().content.find("программирование AutoMindAI")!=std::string::npos);
 e.use_automatic_interaction_mode();
 CHECK(e.automatic_interaction_mode());
 CHECK(e.send("Проверь двигатель").success);
 CHECK(e.interaction_mode()==InteractionMode::Diagnostics);
}
void automatic_mode_updates_even_when_provider_fails() {
 auto p=std::make_shared<FakeProvider>();
 p->fail=true;
 ConversationEngine e(p);
 auto result=e.send("Привет, как дела?");
 CHECK(!result.success);
 CHECK(e.interaction_mode()==InteractionMode::Social);
 CHECK(e.history().empty());
}
void state_access_does_not_wait_for_generation(){
 auto entered=std::make_shared<std::promise<void>>();
 auto release=std::make_shared<std::promise<void>>();
 auto provider=std::make_shared<BlockingProvider>(entered,release->get_future().share());
 ConversationEngine engine(provider);
 ConversationResult result;
 std::thread sender([&]{result=engine.send("hold request");});
 entered->get_future().wait();
 auto history_read=std::async(std::launch::async,[&]{return engine.history();});
 auto reset_call=std::async(std::launch::async,[&]{engine.reset();});
 const bool history_is_responsive=history_read.wait_for(std::chrono::milliseconds(1000))==std::future_status::ready;
 const bool reset_is_responsive=reset_call.wait_for(std::chrono::milliseconds(1000))==std::future_status::ready;
 release->set_value();
 sender.join();
 history_read.get();
 reset_call.get();
 CHECK(history_is_responsive);
 CHECK(reset_is_responsive);
 CHECK(result.success);
 CHECK(engine.history().empty());
}
void no_provider(){ConversationEngine e(nullptr);auto r=e.send("Hi");CHECK(!r.success);CHECK(r.error.find("provider")!=std::string::npos);}
}
int main(){success_context();empty_rejected();failure_rolls_back();exception_caught();bounded_history();failed_turn_preserves_trimmed_history();options_sanitized();restore_history_round_trip();restore_history_rejects_invalid_data();conversation_engine_routes_modes();manual_mode_override_and_auto_resume();automatic_mode_updates_even_when_provider_fails();state_access_does_not_wait_for_generation();no_provider();if(failures){std::cerr<<failures<<" AI tests failed\n";return 1;}std::cout<<"All AI core tests passed\n";return 0;}
