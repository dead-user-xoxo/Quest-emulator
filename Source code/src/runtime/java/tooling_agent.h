#pragma once
#include <jni.h>
#include <jvmti.h>
// 0: invoke original body; 1: return replacement; 2: propagate pending JNI exception.
using QuestEmulatorJvmtiCallback = jint (JNICALL*)(JNIEnv*, jobject, const jvalue*, jint, jvalue*, void*);
using QuestEmulatorJvmtiRelease = void (*)(void*);
extern "C" {
JNIEXPORT jvmtiEnv* QuestEmulatorJvmtiEnvironment();
JNIEXPORT jint QuestEmulatorJvmtiStatus();
JNIEXPORT jint QuestEmulatorJvmtiInstallHook(jmethodID, QuestEmulatorJvmtiCallback, void*, QuestEmulatorJvmtiRelease);
JNIEXPORT jint QuestEmulatorJvmtiRemoveHook(jmethodID);
JNIEXPORT jint QuestEmulatorJvmtiDispatchHook(JNIEnv*, jmethodID, jobject, const jvalue*, jint, jvalue*);
}
