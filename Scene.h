#pragma once
struct SceneReport {
  int width,height,frames;
  double fps,low,mean,slow,ms[65536];
  wchar_t status[180];
};
bool renderScene(void* adapter,volatile LONG *stop,SceneReport& report);
