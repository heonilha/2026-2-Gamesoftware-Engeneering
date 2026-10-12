#include "stdafx.h"
#include "Monitor.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#pragma comment(lib, "Ws2_32.lib")

namespace
{
	const float RETRY_SECONDS = 2.f;
	const float SNAPSHOT_SECONDS = 1.f;
	const size_t MAX_BACKLOG = 512 * 1024;   // a monitor this far behind is stuck; drop and reconnect
	const int PROTOCOL_VERSION = 1;

	std::string WideToUtf8(const std::wstring& w)
	{
		if (w.empty())
			return std::string();
		const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
		std::string s(n, '\0');
		WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
		return s;
	}
}

// ---------------------------------------------------------------------------
// JsonWriter
// ---------------------------------------------------------------------------
void JsonWriter::Separate()
{
	if (m_AfterKey)
	{
		m_AfterKey = false;
		return;
	}
	if (!m_HasItem.empty())
	{
		if (m_HasItem.back())
			m_S += ',';
		m_HasItem.back() = true;
	}
}

void JsonWriter::String(const std::string& utf8)
{
	m_S += '"';
	for (const char ch : utf8)
	{
		const unsigned char c = (unsigned char)ch;
		switch (c)
		{
		case '"': m_S += "\\\""; break;
		case '\\': m_S += "\\\\"; break;
		case '\n': m_S += "\\n"; break;
		case '\r': m_S += "\\r"; break;
		case '\t': m_S += "\\t"; break;
		default:
			if (c < 0x20)
			{
				char buf[8];
				sprintf_s(buf, "\\u%04x", c);
				m_S += buf;
			}
			else
				m_S += ch;
		}
	}
	m_S += '"';
}

JsonWriter& JsonWriter::BeginObject()
{
	Separate();
	m_S += '{';
	m_HasItem.push_back(false);
	return *this;
}

JsonWriter& JsonWriter::EndObject()
{
	m_S += '}';
	m_HasItem.pop_back();
	return *this;
}

JsonWriter& JsonWriter::BeginArray()
{
	Separate();
	m_S += '[';
	m_HasItem.push_back(false);
	return *this;
}

JsonWriter& JsonWriter::EndArray()
{
	m_S += ']';
	m_HasItem.pop_back();
	return *this;
}

JsonWriter& JsonWriter::Key(const char* key)
{
	Separate();
	String(key);
	m_S += ':';
	m_AfterKey = true;
	return *this;
}

JsonWriter& JsonWriter::Value(const char* v)
{
	Separate();
	String(v ? v : "");
	return *this;
}

JsonWriter& JsonWriter::Value(const std::string& v)
{
	Separate();
	String(v);
	return *this;
}

JsonWriter& JsonWriter::Value(const wchar_t* v)
{
	return Value(std::wstring(v ? v : L""));
}

JsonWriter& JsonWriter::Value(const std::wstring& v)
{
	Separate();
	String(WideToUtf8(v));
	return *this;
}

JsonWriter& JsonWriter::Value(int v)
{
	Separate();
	m_S += std::to_string(v);
	return *this;
}

JsonWriter& JsonWriter::Value(uint32_t v)
{
	Separate();
	m_S += std::to_string(v);
	return *this;
}

JsonWriter& JsonWriter::Value(double v)
{
	Separate();
	if (!std::isfinite(v))
	{
		m_S += "null";
		return *this;
	}
	char buf[32];
	sprintf_s(buf, "%.6g", v);
	m_S += buf;
	return *this;
}

JsonWriter& JsonWriter::Value(bool v)
{
	Separate();
	m_S += v ? "true" : "false";
	return *this;
}

JsonWriter& JsonWriter::Null()
{
	Separate();
	m_S += "null";
	return *this;
}

// ---------------------------------------------------------------------------
// MonitorClient
// ---------------------------------------------------------------------------
MonitorClient::~MonitorClient()
{
	if (m_State == State::Connected)
	{
		JsonWriter w = Begin("bye");
		Send(w);
		Flush();
	}
	Close(0.f);
	if (m_WsaReady)
		WSACleanup();
}

void MonitorClient::Configure(const std::string& host, int port, const std::string& worldId, const std::wstring& worldName)
{
	m_Host = host;
	m_Port = port;
	m_WorldId = worldId;
	m_WorldName = worldName;
	if (!m_WsaReady)
	{
		WSADATA wsa;
		m_WsaReady = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
	}
	m_Enabled = m_WsaReady;
	m_RetryT = 0.f;
}

void MonitorClient::Update(float dt)
{
	m_Uptime += dt;
	m_SnapshotT += dt;
	if (!m_Enabled)
		return;
	switch (m_State)
	{
	case State::Idle:
		m_RetryT -= dt;
		if (m_RetryT <= 0.f)
			StartConnect();
		break;
	case State::Connecting:
		PollConnect();
		break;
	case State::Connected:
	{
		// the monitor never talks back; reading only detects that it went away
		char buf[256];
		const int n = recv((SOCKET)m_Socket, buf, sizeof(buf), 0);
		if (n == 0 || (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK))
		{
			Close(RETRY_SECONDS);
			return;
		}
		Flush();
		break;
	}
	}
}

void MonitorClient::StartConnect()
{
	addrinfo hints = {};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	addrinfo* result = nullptr;
	if (getaddrinfo(m_Host.c_str(), std::to_string(m_Port).c_str(), &hints, &result) != 0 || !result)
	{
		m_RetryT = RETRY_SECONDS;
		return;
	}
	const SOCKET s = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
	if (s == INVALID_SOCKET)
	{
		freeaddrinfo(result);
		m_RetryT = RETRY_SECONDS;
		return;
	}
	u_long nonBlocking = 1;
	ioctlsocket(s, FIONBIO, &nonBlocking);
	BOOL noDelay = TRUE;
	setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&noDelay, sizeof(noDelay));

	const int rc = connect(s, result->ai_addr, (int)result->ai_addrlen);
	freeaddrinfo(result);
	m_Socket = (uintptr_t)s;
	if (rc == 0)
	{
		m_State = State::Connected;
		SendHello();
	}
	else if (WSAGetLastError() == WSAEWOULDBLOCK)
		m_State = State::Connecting;
	else
		Close(RETRY_SECONDS);
}

void MonitorClient::PollConnect()
{
	const SOCKET s = (SOCKET)m_Socket;
	fd_set writable, failed;
	FD_ZERO(&writable);
	FD_ZERO(&failed);
	FD_SET(s, &writable);
	FD_SET(s, &failed);
	timeval zero = { 0, 0 };
	if (select(0, nullptr, &writable, &failed, &zero) <= 0)
		return;   // still in progress
	if (FD_ISSET(s, &failed))
	{
		Close(RETRY_SECONDS);   // nobody listening (refused)
		return;
	}
	m_State = State::Connected;
	SendHello();
}

void MonitorClient::SendHello()
{
	m_Out.clear();
	m_SnapshotT = SNAPSHOT_SECONDS;   // first snapshot right after the handshake
	JsonWriter w = Begin("hello");
	w.Field("protocol", PROTOCOL_VERSION);
	w.Field("world_name", m_WorldName);
	w.Field("pid", (int)GetCurrentProcessId());
#ifdef _DEBUG
	w.Field("build", "debug");
#else
	w.Field("build", "release");
#endif
	Send(w);
}

void MonitorClient::Flush()
{
	while (!m_Out.empty())
	{
		const int n = send((SOCKET)m_Socket, m_Out.data(), (int)std::min<size_t>(m_Out.size(), 64 * 1024), 0);
		if (n > 0)
		{
			m_Out.erase(0, (size_t)n);
			continue;
		}
		if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
			break;
		Close(RETRY_SECONDS);
		return;
	}
}

void MonitorClient::Close(float retryDelay)
{
	if (m_Socket != ~(uintptr_t)0)
		closesocket((SOCKET)m_Socket);
	m_Socket = ~(uintptr_t)0;
	m_State = State::Idle;
	m_RetryT = retryDelay;
	m_Out.clear();
}

bool MonitorClient::SnapshotDue()
{
	if (m_State != State::Connected || m_SnapshotT < SNAPSHOT_SECONDS)
		return false;
	m_SnapshotT = 0.f;
	return true;
}

JsonWriter MonitorClient::Begin(const char* type)
{
	JsonWriter w;
	w.BeginObject();
	w.Field("type", type);
	w.Field("world", m_WorldId);
	w.Field("seq", ++m_Seq);
	w.Field("t", (double)m_Uptime);
	return w;
}

JsonWriter MonitorClient::BeginEvent(const char* name)
{
	JsonWriter w = Begin("event");
	w.Field("name", name);
	return w;
}

void MonitorClient::Send(JsonWriter& w)
{
	w.EndObject();
	if (m_State != State::Connected)
		return;
	if (m_Out.size() > MAX_BACKLOG)
	{
		Close(RETRY_SECONDS);
		return;
	}
	m_Out += w.Str();
	m_Out += '\n';
}
