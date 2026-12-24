package android.speech.tts;
import java.util.*;
public class TextToSpeech {
 public static final int SUCCESS=0, ERROR=-1, QUEUE_FLUSH=0, QUEUE_ADD=1;
 public static final class Engine { public static final String KEY_FEATURE_NOT_INSTALLED="notInstalled"; }
 public interface Fake { }
 private UtteranceProgressListener listener; public final List<String> ids=new ArrayList<>(); public final List<String> texts=new ArrayList<>(); public int failIndex=-1;
 public void setOnUtteranceProgressListener(UtteranceProgressListener l){listener=l;} public UtteranceProgressListener getListener(){return listener;}
 public Set<Voice> getVoices(){return new HashSet<>(Arrays.asList(new Voice()));} public int setVoice(Voice v){return SUCCESS;} public int setSpeechRate(float f){return SUCCESS;}
 public static int getMaxSpeechInputLength(){return 4000;} public int stop(){return SUCCESS;}
 public int speak(String text,int queue,Object params,String id){int i=ids.size();ids.add(id);texts.add(text);return i==failIndex?ERROR:SUCCESS;}
 public void done(String id){listener.onDone(id);} public void range(String id,int s,int e){listener.onRangeStart(id,s,e,0);} public void started(String id){listener.onStart(id);}
}
