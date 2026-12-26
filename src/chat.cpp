#include "chat.h"
#include "output.h"
#include "aiml_runtime.h"
#include "gemma_bridge_route.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cstdlib>

namespace micronaut {

struct ChatMessage {
    std::string role;
    std::string content;
};

static std::mutex chat_mu;
static std::map<std::string, std::vector<ChatMessage>> sessions;
static std::map<std::string, std::uint64_t> session_sequences;
static bool session_log_loaded = false;

std::string chat_session_log_path() {
    if (const char* configured = std::getenv("MICRONAUT_SESSION_LOG"))
        if (*configured) return configured;
#ifdef MICRONAUT_SOURCE_ROOT
    return (std::filesystem::path(MICRONAUT_SOURCE_ROOT) / "build" / "io" / "micronaut-sessions.jsonl").string();
#else
    return (std::filesystem::current_path() / "micronaut-sessions.jsonl").string();
#endif
}

static nlohmann::json session_event(const std::string& id, std::uint64_t sequence,
                                   const std::string& action, const ChatMessage* user = nullptr,
                                   const ChatMessage* assistant = nullptr) {
    nlohmann::json event = {{"schema", "micronaut.session-event.v1"}, {"session_id", id},
                            {"sequence", sequence}, {"action", action}};
    if (user) event["user"] = {{"role", user->role}, {"content", user->content}};
    if (assistant) event["assistant"] = {{"role", assistant->role}, {"content", assistant->content}};
    return {{"@session", std::move(event)}};
}

static void append_session_event_locked(const nlohmann::json& record) {
    const auto path = std::filesystem::path(chat_session_log_path());
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) throw std::runtime_error("cannot open JsonML session log: " + path.string());
    out << record.dump() << '\n';
    out.flush();
    if (!out) throw std::runtime_error("cannot append JsonML session log: " + path.string());
}

static void ensure_sessions_loaded_locked() {
    if (session_log_loaded) return;
    const auto path = std::filesystem::path(chat_session_log_path());
    if (!std::filesystem::exists(path)) { session_log_loaded = true; return; }
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read JsonML session log: " + path.string());
    try {
        std::string line;
        std::size_t line_number = 0;
        while (std::getline(in, line)) {
            ++line_number;
            if (line.empty()) continue;
            const auto row = nlohmann::json::parse(line);
            if (!row.is_object() || !row.contains("@session") || !row["@session"].is_object())
                throw std::runtime_error("invalid JsonML session envelope at line " + std::to_string(line_number));
            const auto& event = row["@session"];
            if (event.value("schema", std::string{}) != "micronaut.session-event.v1")
                throw std::runtime_error("unsupported JsonML session event at line " + std::to_string(line_number));
            const auto id = event.at("session_id").get<std::string>();
            const auto sequence = event.at("sequence").get<std::uint64_t>();
            session_sequences[id] = std::max(session_sequences[id], sequence);
            const auto action = event.at("action").get<std::string>();
            if (action == "reset") { sessions[id].clear(); continue; }
            if (action != "exchange") throw std::runtime_error("unknown JsonML session action at line " + std::to_string(line_number));
            const auto& user = event.at("user");
            const auto& assistant = event.at("assistant");
            if (user.value("role", std::string{}) != "user" || assistant.value("role", std::string{}) != "assistant")
                throw std::runtime_error("invalid JsonML conversation roles at line " + std::to_string(line_number));
            sessions[id].push_back({"user", user.at("content").get<std::string>()});
            sessions[id].push_back({"assistant", assistant.at("content").get<std::string>()});
        }
        if (!in.eof()) throw std::runtime_error("failed while reading JsonML session log: " + path.string());
        session_log_loaded = true;
    } catch (...) {
        sessions.clear(); session_sequences.clear();
        throw;
    }
}

MicronautResult chat_execute(const MicronautOp& op) {
    auto start = Clock::now();
    MicronautResult r;
    r.id = op.id;
    r.op = op.op;

    if (op.op == "chat.create") {
        std::string session = op.payload.get("sessionId", op.id);
        std::lock_guard<std::mutex> lock(chat_mu);
        try {
            ensure_sessions_loaded_locked();
            append_session_event_locked(session_event(session, ++session_sequences[session], "reset"));
            sessions[session].clear();
        } catch (const std::exception& error) {
            r.ok = false; r.error_code = "CHAT_SESSION_LOG_FAILED"; r.error_message = error.what(); return r;
        }
        aiml_runtime_reset_session(session);
        r.ok = true;
        r.result_json = "{\"sessionId\":\"" + json_escape(session) + "\"}";
    } else if (op.op == "chat.history") {
        std::lock_guard<std::mutex> lock(chat_mu);
        try { ensure_sessions_loaded_locked(); }
        catch (const std::exception& error) { r.ok = false; r.error_code = "CHAT_SESSION_LOG_INVALID"; r.error_message = error.what(); return r; }
        const auto to_messages = [](const std::vector<ChatMessage>& history) {
            nlohmann::json messages = nlohmann::json::array();
            for (const auto& message : history) messages.push_back({{"role", message.role}, {"content", message.content}});
            return messages;
        };
        if (op.payload.has("sessionId")) {
            const auto session = op.payload.get("sessionId");
            r.result_json = nlohmann::json{{"sessionId", session}, {"messages", to_messages(sessions[session])}, {"format", "jsonml.session.v1"}}.dump();
        } else {
            nlohmann::json all = nlohmann::json::object();
            for (const auto& [session, history] : sessions) all[session] = to_messages(history);
            r.result_json = nlohmann::json{{"sessions", all}, {"format", "jsonml.session.v1"}}.dump();
        }
        r.ok = true;
    } else if (op.op == "chat.generate") {
        std::string session = op.payload.get("sessionId", "default");
        std::string prompt = op.payload.get("prompt", op.payload.get("content", ""));
        bool stream = op.payload.get("stream", "false") == "true";

        if (prompt.empty()) {
            r.ok = false;
            r.error_code = "CHAT_PROMPT_EMPTY";
            r.error_message = "A non-empty prompt is required.";
            r.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
            return r;
        }

        nlohmann::json bridge_selection;
        if (!op.raw.empty()) {
            try {
                auto request=nlohmann::json::parse(op.raw);
                if (request.is_object()&&request.contains("bridge"))
                    bridge_selection=gemma_bridge_route::evaluate(op,prompt);
            } catch (const std::exception& error) {
                r.ok=false;r.error_code="GEMMA_BRIDGE_REJECTED";r.error_message=error.what();
                return r;
            }
        }
        std::optional<std::string> selected_text;
        if (!bridge_selection.is_null()&&
            (bridge_selection.value("selection",std::string{})=="verified_plain_template"||
             bridge_selection.value("selection",std::string{})=="verified_vector_response"))
            selected_text=bridge_selection.at("text").get<std::string>();

        std::string runtime_error;
        if (!aiml_runtime_ensure_loaded(&runtime_error)) {
            r.ok = false;
            // A rejected category plan is not a missing corpus; report the
            // specific fault when the runtime identifies one.
            const auto code = aiml_runtime_error_code();
            r.error_code = code.empty() ? "AIML_CORPUS_UNAVAILABLE" : code;
            r.error_message = runtime_error;
            r.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
            return r;
        }
        {
            std::lock_guard<std::mutex> lock(chat_mu);
            try {
                ensure_sessions_loaded_locked();
                const auto found = sessions.find(session);
                if (found != sessions.end() && found->second.size() >= 2) {
                    const auto& messages = found->second;
                    const auto& previous_user = messages[messages.size() - 2];
                    const auto& previous_assistant = messages.back();
                    if (previous_user.role == "user" && previous_assistant.role == "assistant")
                        aiml_runtime_record_response(session, previous_user.content, previous_assistant.content);
                }
            } catch (const std::exception& error) {
                r.ok = false; r.error_code = "CHAT_SESSION_LOG_INVALID"; r.error_message = error.what();
                r.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
                return r;
            }
        }
        const auto generated = selected_text ? selected_text : aiml_runtime_generate(session, prompt, &runtime_error);
        if (!generated) {
            r.ok = false;
            r.error_code = "AIML_GENERATION_FAILED";
            r.error_message = runtime_error;
            r.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
            return r;
        }
        const std::string& text = *generated;
        if (selected_text) aiml_runtime_record_response(session,prompt,text);

        if (stream) {
            std::istringstream words(text);
            std::string token;
            int idx = 0;
            while (words >> token) {
                output().event(op.id, "token", "{\"token\":\"" + json_escape(token) +
                                               "\",\"index\":" + std::to_string(idx++) + "}");
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
            }
        }

        {
            std::lock_guard<std::mutex> lock(chat_mu);
            try {
                ensure_sessions_loaded_locked();
                const ChatMessage user{"user", prompt}, assistant{"assistant", text};
                append_session_event_locked(session_event(session, ++session_sequences[session], "exchange", &user, &assistant));
                sessions[session].push_back(user);
                sessions[session].push_back(assistant);
            } catch (const std::exception& error) {
                r.ok = false; r.error_code = "CHAT_SESSION_LOG_FAILED"; r.error_message = error.what();
                r.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
                return r;
            }
        }

        r.ok = true;
        r.result_json = "{\"text\":\"" + json_escape(text) + "\",\"tokens\":" +
                        std::to_string(static_cast<int>(std::count(text.begin(), text.end(), ' ') + 1)) +
                        ",\"sessionId\":\"" + json_escape(session) + "\""+
                        (bridge_selection.is_null()?"":",\"bridge\":"+bridge_selection.dump())+"}";
    } else {
        r.ok = false;
        r.error_code = "CHAT_OP_UNKNOWN";
        r.error_message = "Unknown chat operation: " + op.op;
    }

    auto end = Clock::now();
    r.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    return r;
}

} // namespace micronaut

