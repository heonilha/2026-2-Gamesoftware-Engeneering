#pragma once

#include <cstdint>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal streaming JSON writer (UTF-8 output). Commas between members are inserted
// automatically, so callers only describe the structure:
//   w.BeginObject().Field("type", "snapshot").Key("npcs").BeginArray() ... .EndArray().EndObject();
// ---------------------------------------------------------------------------
class JsonWriter
{
public:
	JsonWriter& BeginObject();
	JsonWriter& EndObject();
	JsonWriter& BeginArray();
	JsonWriter& EndArray();
	JsonWriter& Key(const char* key);

	JsonWriter& Value(const char* v);
	JsonWriter& Value(const std::string& v);
	JsonWriter& Value(const wchar_t* v);
	JsonWriter& Value(const std::wstring& v);
	JsonWriter& Value(int v);
	JsonWriter& Value(uint32_t v);
	JsonWriter& Value(double v);
	JsonWriter& Value(bool v);
	JsonWriter& Null();

	template <class T>
	JsonWriter& Field(const char* key, const T& v)
	{
		Key(key);
		return Value(v);
	}

	const std::string& Str() const { return m_S; }

private:
	void Separate();
	void String(const std::string& utf8);

	std::string m_S;
	std::vector<bool> m_HasItem;   // per open container: whether a member was written
	bool m_AfterKey = false;
};

// ---------------------------------------------------------------------------
// Sends the game's state to the local monitoring server as newline-delimited JSON over TCP
// (one message per line, see Tools/monitor/PROTOCOL.md). Everything is non-blocking: when
// no monitor is running the game keeps playing and quietly retries the connection, and
// messages produced while disconnected are dropped (snapshots always carry full state).
// ---------------------------------------------------------------------------
class MonitorClient
{
public:
	MonitorClient() = default;
	~MonitorClient();
	MonitorClient(const MonitorClient&) = delete;
	MonitorClient& operator=(const MonitorClient&) = delete;

	// worldId identifies this game process to the monitor; future worlds use their own id.
	void Configure(const std::string& host, int port, const std::string& worldId, const std::wstring& worldName);
	void Disable() { m_Enabled = false; }
	void Update(float dt);

	bool Connected() const { return m_State == State::Connected; }
	bool SnapshotDue();                 // true about once per interval while connected
	float Uptime() const { return m_Uptime; }
	const std::string& WorldId() const { return m_WorldId; }

	// Opens a message object with the common header (type, world, t); finish it with Send.
	JsonWriter Begin(const char* type);
	// Event shortcut: Begin("event") plus the event name.
	JsonWriter BeginEvent(const char* name);
	void Send(JsonWriter& w);           // closes the object opened by Begin and queues the line

private:
	enum class State { Idle, Connecting, Connected };

	void StartConnect();
	void PollConnect();
	void Flush();
	void Close(float retryDelay);
	void SendHello();

	bool m_Enabled = false;
	bool m_WsaReady = false;
	std::string m_Host = "127.0.0.1";
	int m_Port = 7770;
	std::string m_WorldId;
	std::wstring m_WorldName;

	State m_State = State::Idle;
	uintptr_t m_Socket = ~(uintptr_t)0;
	float m_RetryT = 0.f;
	float m_Uptime = 0.f;
	float m_SnapshotT = 0.f;
	uint32_t m_Seq = 0;
	std::string m_Out;                  // bytes queued but not yet accepted by the socket
};
