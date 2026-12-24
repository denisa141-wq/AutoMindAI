package com.automindai;
import android.speech.tts.TextToSpeech;
import java.util.*;
public final class VoiceOutputSelfTest {
 static class Events implements VoiceOutput.Listener {
  int trueCount,falseCount,errors; final List<String> ranges=new ArrayList<>();
  public void onSpeakingChanged(boolean b){if(b)trueCount++;else falseCount++;}
  public void onTextRange(String s){ranges.add(s);} public void onError(String s){errors++;}
 }
 static void ok(boolean v,String m){if(!v)throw new AssertionError(m);}
 public static void main(String[] args){
  Events e=new Events(); VoiceOutput out=new VoiceOutput(e); TextToSpeech t=new TextToSpeech(); out.prepare(t);
  out.speak("Первая реплика. "+"дополнительный текст ".repeat(30));
  String old=t.ids.get(0); ok(t.ids.size()>1,"chunks generated");
  out.speak("Новая реплика"); String current=t.ids.get(t.ids.size()-1);
  ok(!old.equals(current),"request ids must be unique");
  t.done(old); ok(e.falseCount==0,"stale completion cannot finish current request");
  t.started(current); t.range(current,0,5); ok(e.ranges.contains("Новая"),"range callback delivered");
  t.done(current); ok(e.falseCount==1,"current request completion delivered once");
  t.done(current); ok(e.falseCount==1,"duplicate completion ignored");
  out.speak("Отмена"); String cancelled=t.ids.get(t.ids.size()-1); out.stop(); t.done(cancelled);
  ok(e.falseCount==2,"stop emits one false state; stale done ignored");
  int beforeClose=t.ids.size(); out.close(); out.speak("После закрытия");
  ok(t.ids.size()==beforeClose,"closed controller must not enqueue new speech");

  Events failed=new Events(); VoiceOutput failing=new VoiceOutput(failed); TextToSpeech bad=new TextToSpeech();
  bad.failIndex=0; failing.prepare(bad); failing.speak("Ошибка синтеза");
  ok(failed.errors==1,"engine ERROR must be reported");
  ok(failed.falseCount==1,"failed request must settle speaking state");
  failing.close();
  System.out.println("VoiceOutputSelfTest: PASS (generation, stale callback, range, duplicate completion, stop, close, engine error)");
 }
}
