// Black Engine - AI assistant core (Aura-style engine copilot, provider layer)
// Supports local models (Ollama, LM Studio) and any OpenAI-compatible API over
// plain HTTP. API keys live in memory or the BLACK_AI_API_KEY environment
// variable only - never persisted by the editor (see saved/ai_config.json).
#pragma once
#include <string>
namespace blk {
struct AiConfig {
    int type = 0; /* 0 = Ollama native (/api/chat), 1 = OpenAI-compatible (/chat/completions under base, e.g. http://127.0.0.1:1234/v1) */
    std::string base = "http://127.0.0.1:11434", model = "llama3.1", key;
};
bool aiChat(const AiConfig& cfg, const std::string& system, const std::string& user, std::string& out, std::string& err);
void aiChatAsync(const AiConfig& cfg, std::string system, std::string user);
bool aiPoll(std::string& out, std::string& err);   // true once the in-flight request has finished
bool aiBusy();
}
