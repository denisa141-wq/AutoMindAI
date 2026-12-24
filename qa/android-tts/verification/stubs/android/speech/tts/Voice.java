package android.speech.tts;
import java.util.*;
public class Voice { public Locale getLocale(){return Locale.forLanguageTag("ru-RU");} public boolean isNetworkConnectionRequired(){return false;} public Set<String> getFeatures(){return Collections.emptySet();} public int getQuality(){return 400;} }
