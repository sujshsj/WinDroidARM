# Keep JNI native bridge methods and callbacks intact under R8
-keep class org.windroid.arm.nativecore.NativeBridge { *; }
-keepclasseswithmembernames class * {
    native <methods>;
}
-keepattributes *Annotation*,Signature,InnerClasses,EnclosingMethod
