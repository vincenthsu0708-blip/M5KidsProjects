# Keep JavascriptInterface methods
-keepclassmembers class com.m5kids.mathgrade5.MainActivity$AndroidBridge {
    @android.webkit.JavascriptInterface <methods>;
}
