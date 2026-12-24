#pragma once
#include <string>
struct GLFWwindow;
namespace blk { extern bool uiInputCaptured; void editorStyle(); void editorInit(GLFWwindow* w, const std::string& level, const std::string& select, bool play); bool editorFrame(int w, int h, float dt); void editorShutdown(); }
