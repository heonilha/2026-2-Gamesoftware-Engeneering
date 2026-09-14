#pragma once

#include <string>

// Decides at startup whether the generated sprite data can simply be loaded, or whether the
// Python generator must run first (files missing, or generator sources changed since the
// assets were built). When a build is needed it runs Tools/asset_gen/build.py as a child
// process and streams its "PROGRESS done total name" lines so the game can draw a loading bar.
// The generator itself caches every sprite, so only changed sprites are redrawn.
class AssetCache
{
public:
	enum class State { Ready, Building, Failed };

	~AssetCache();

	void Begin();          // check files and start a build if needed
	void Poll();           // call every frame while Building

	State GetState() const { return m_State; }
	float Progress() const { return m_Total > 0 ? (float)m_Done / m_Total : 0.f; }
	int Done() const { return m_Done; }
	int Total() const { return m_Total; }
	const std::string& CurrentItem() const { return m_Item; }
	const std::string& Reason() const { return m_Reason; }
	const std::string& Error() const { return m_Error; }

	static std::string ComputeSourceHash(const std::string& generatorDir);

private:
	bool StartBuild();
	void HandleLine(const std::string& line);
	void Close();

	State m_State = State::Ready;
	std::string m_Reason;
	std::string m_Error;
	std::string m_Item;
	int m_Done = 0;
	int m_Total = 0;
	std::string m_Buffer;
	void* m_Process = nullptr;
	void* m_Pipe = nullptr;
};
