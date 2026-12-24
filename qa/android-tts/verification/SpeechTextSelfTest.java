package com.automindai;
import java.util.List;
public final class SpeechTextSelfTest {
  private static void eq(Object a,Object b){if(!a.equals(b))throw new AssertionError("expected="+a+" actual="+b);}
  private static void ok(boolean v,String m){if(!v)throw new AssertionError(m);}
  public static void main(String[] args){
    eq(List.of("Привет мир Фрагмент кода на экране."), SpeechText.chunks("**Привет** мир\n```x = 1```",100));
    eq(List.of("Раз два.","Три"), SpeechText.chunks("Раз два. Три",10));
    eq(List.of("abc","def"), SpeechText.chunks("abc def",5));
    eq(List.of("abcde","fg"), SpeechText.chunks("abcdefg",5));
    eq(List.of("Проверка ссылки и подписи."), SpeechText.chunks("Проверка [ссылки](https://example.com) и **подписи**.",100));
    eq(List.of("Изображение: схема"), SpeechText.chunks("Изображение: ![схема](https://example.com/a.png)",100));
    eq(List.of("Ссылка: ссылка."), SpeechText.chunks("Ссылка: https://example.com/path.",100));
    eq(List.of(), SpeechText.chunks("  ",5));
    String emoji="А😀Б";
    for(int limit=2;limit<=4;limit++) for(String chunk:SpeechText.chunks(emoji,limit))
      ok(!(chunk.length()==1 && (Character.isHighSurrogate(chunk.charAt(0))||Character.isLowSurrogate(chunk.charAt(0)))),"split surrogate");
    String longText="слово ".repeat(1000);
    for(String chunk:SpeechText.chunks(longText,220)) ok(chunk.length()<=220,"chunk too long");
    boolean threw=false; try{SpeechText.chunks("x",1);}catch(IllegalArgumentException e){threw=true;} ok(threw,"limit validation");
    System.out.println("SpeechTextSelfTest: PASS (10 scenarios)");
  }
}
