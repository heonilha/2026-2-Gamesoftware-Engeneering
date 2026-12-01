#include "stdafx.h"
#include "Rumor.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>

#include "TextUtil.h"

namespace
{
	float F(const std::string& s) { return (float)std::atof(s.c_str()); }

	void ReplaceAll(std::wstring& s, const std::wstring& from, const std::wstring& to)
	{
		for (size_t p = s.find(from); p != std::wstring::npos; p = s.find(from, p + to.size()))
			s.replace(p, from.size(), to);
	}

	// native Korean counting words: "한 명", "두 명", ... "여러 명"
	std::wstring CountWord(int n)
	{
		static const wchar_t* const W[] = { L"한", L"두", L"세", L"네", L"다섯" };
		return n >= 1 && n <= 5 ? W[n - 1] : L"여러";
	}

	const std::vector<std::wstring> EMPTY;
}

// ---------------------------------------------------------------------------
// data
// ---------------------------------------------------------------------------
bool RumorDB::Load(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
	{
		std::cout << "Rumor data missing: " << path << "\n";
		return false;
	}
	std::stringstream lines(content);
	std::string raw, type, id;
	while (std::getline(lines, raw))
	{
		const std::string line = TextUtil::Trim(raw);
		if (line.empty() || line[0] == '#')
			continue;
		if (line.front() == '[' && line.back() == ']')
		{
			std::istringstream head(line.substr(1, line.size() - 2));
			type.clear();
			id.clear();
			head >> type >> id;
			if (type == "rumor")
				m_Defs[id].id = id;
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		const std::string key = TextUtil::Trim(line.substr(0, colon));
		const std::string v = TextUtil::Trim(line.substr(colon + 1));
		if (type == "rumor")
		{
			RumorDef& d = m_Defs[id];
			if (key == "valence") d.valence = F(v);
			else if (key == "heat") d.heat = F(v);
			else if (key == "safety") d.safety = F(v);
			else if (key == "cheer") d.cheer = F(v);
			else if (key == "trust") d.trust = F(v);
			else if (key == "exaggerates") d.exaggerates = v == "true";
			else if (key == "witness") d.witness.push_back(TextUtil::Utf8ToWide(v));
			else if (key == "hearsay") d.hearsay.push_back(TextUtil::Utf8ToWide(v));
			else if (key == "exaggerated") d.exaggerated.push_back(TextUtil::Utf8ToWide(v));
			else if (key == "unknown") d.unknown.push_back(TextUtil::Utf8ToWide(v));
			else if (key == "denied") d.denied.push_back(TextUtil::Utf8ToWide(v));
		}
		else if (type == "chatter" && key == "line")
			m_Chatter[id].push_back(TextUtil::Utf8ToWide(v));
	}
	return !m_Defs.empty();
}

const RumorDef* RumorDB::Find(const std::string& id) const
{
	auto it = m_Defs.find(id);
	return it == m_Defs.end() ? nullptr : &it->second;
}

const std::vector<std::wstring>& RumorDB::Chatter(const std::string& mood) const
{
	auto it = m_Chatter.find(mood);
	return it == m_Chatter.end() ? EMPTY : it->second;
}

// ---------------------------------------------------------------------------
// save game
// ---------------------------------------------------------------------------
Json RumorSystem::SaveJson() const
{
	Json j = Json::MakeObject();
	j.Set("retellings", m_Retellings);
	j.Set("distortions", m_Distortions);
	Json list = Json::MakeArray();
	for (const Rumor& r : m_Rumors)
	{
		Json o = Json::MakeObject();
		o.Set("id", r.id);
		o.Set("root", r.root);
		o.Set("type", r.fact.type);
		o.Set("subject", r.fact.subject);
		o.Set("subject_is_player", r.fact.subjectIsPlayer);
		o.Set("subject_known", r.subjectKnown);
		o.Set("misattributed", r.misattributed);
		o.Set("denied", r.denied);
		o.Set("exaggeration", r.exaggeration);
		o.Set("origin", r.origin);
		o.Set("village", r.fact.village);
		o.Set("count", r.fact.count);
		o.Set("born", r.born);
		o.Set("reinforced", r.lastReinforced);
		o.Set("heat", r.heat);
		o.Set("subject_name", TextUtil::WideToUtf8(r.fact.subjectName));
		o.Set("victim_name", TextUtil::WideToUtf8(r.fact.victimName));
		o.Set("place", TextUtil::WideToUtf8(r.fact.placeName));
		list.Push(std::move(o));
	}
	j.Set("list", std::move(list));
	Json cols = Json::MakeArray();
	for (const char* c : { "npc", "rumor", "belief", "heard_at", "witnessed" })
		cols.Push(c);
	j.Set("belief_columns", std::move(cols));
	Json rows = Json::MakeArray();
	for (size_t n = 0; n < m_Beliefs.size(); ++n)
		for (const Belief& b : m_Beliefs[n])
		{
			Json row = Json::MakeArray();
			row.Push((int)n);
			row.Push(b.rumor);
			row.Push(b.belief);
			row.Push(b.heardAt);
			row.Push(b.witnessed ? 1 : 0);
			rows.Push(std::move(row));
		}
	j.Set("beliefs", std::move(rows));
	return j;
}

void RumorSystem::LoadJson(const Json& j)
{
	m_Rumors.clear();
	for (std::vector<Belief>& bs : m_Beliefs)
		bs.clear();
	m_Retellings = std::max(0, j.Get("retellings").Int());
	m_Distortions = std::max(0, j.Get("distortions").Int());
	const int V = (int)m_Villages.size();
	for (const Json& o : j.Get("list").Items())
	{
		const RumorDef* def = m_DB ? m_DB->Find(o.Get("type").Str()) : nullptr;
		if (!def || o.Get("id").Int(-1) != (int)m_Rumors.size())
			continue;   // unknown type or out of order: skip it (later ids would be off, see beliefs)
		Rumor r;
		r.id = (int)m_Rumors.size();
		r.root = std::max(0, std::min(o.Get("root").Int(r.id), r.id));
		r.def = def;
		r.fact.type = def->id;
		r.fact.subject = o.Get("subject").Int(-1);
		r.fact.subjectIsPlayer = o.Get("subject_is_player").Bool();
		r.subjectKnown = o.Get("subject_known").Bool(true);
		r.misattributed = o.Get("misattributed").Bool();
		r.denied = o.Get("denied").Bool();
		r.exaggeration = o.Get("exaggeration").Int();
		const int origin = o.Get("origin").Int(-1), village = o.Get("village").Int(-1);
		r.origin = origin < V ? origin : -1;
		r.fact.village = village < V ? village : -1;
		r.fact.count = std::max(1, o.Get("count").Int(1));
		r.born = o.Get("born").Num();
		r.lastReinforced = o.Get("reinforced").Num(r.born);
		r.heat = o.Get("heat").Float(1.f);
		r.fact.subjectName = TextUtil::Utf8ToWide(o.Get("subject_name").Str());
		r.fact.victimName = TextUtil::Utf8ToWide(o.Get("victim_name").Str());
		r.fact.placeName = TextUtil::Utf8ToWide(o.Get("place").Str());
		m_Rumors.push_back(r);
	}
	for (const Json& row : j.Get("beliefs").Items())
	{
		const int npc = row.At(0).Int(-1), rumor = row.At(1).Int(-1);
		if (npc >= 0 && npc < (int)m_Beliefs.size() && rumor >= 0 && rumor < (int)m_Rumors.size() &&
			(int)m_Beliefs[npc].size() < MAX_BELIEFS)
			m_Beliefs[npc].push_back({ rumor, row.At(2).Float(1.f), row.At(3).Num(), row.At(4).Bool() });
	}
}

// ---------------------------------------------------------------------------
// simulation
// ---------------------------------------------------------------------------
void RumorSystem::Init(const RumorDB* db, const std::vector<RumorVillage>& villages, int npcCount, uint32_t seed)
{
	m_DB = db;
	m_Villages = villages;
	m_Moods.assign(villages.size(), VillageMood());
	m_Rumors.clear();
	m_Beliefs.assign(npcCount, std::vector<Belief>());
	m_NpcVillage.assign(npcCount, -1);
	m_NpcAlive.assign(npcCount, 0);
	m_Rng.seed(seed);
	m_MoodT = 0.f;
	m_Retellings = m_Distortions = 0;
	ComputeMoods();
}

float RumorSystem::Rand01()
{
	return std::uniform_real_distribution<float>(0.f, 1.f)(m_Rng);
}

void RumorSystem::SetNpc(int npc, int village, bool alive)
{
	if (npc < 0 || npc >= (int)m_NpcVillage.size())
		return;
	m_NpcVillage[npc] = village;
	m_NpcAlive[npc] = alive ? 1 : 0;
}

void RumorSystem::ForgetNpc(int npc)
{
	if (npc >= 0 && npc < (int)m_Beliefs.size())
		m_Beliefs[npc].clear();
}

int RumorSystem::NewRumor(const RumorDef* def, const RumorFact& fact, int origin, double now)
{
	Rumor r;
	r.id = (int)m_Rumors.size();
	r.root = r.id;
	r.def = def;
	r.fact = fact;
	r.subjectKnown = true;   // the original is the truth; "nobody knows who" is a version (see Report)
	r.origin = origin;
	r.born = r.lastReinforced = now;
	r.heat = std::min(1.f, def->heat);
	m_Rumors.push_back(r);
	return r.id;
}

// The version of `rumor` with the given twist, created on first use. Versions share the root's heat.
int RumorSystem::Version(int rumor, int exaggeration, bool known, const RumorSuspect* blame, double now, bool denied)
{
	const Rumor base = m_Rumors[rumor];
	const int root = base.root;
	for (const Rumor& r : m_Rumors)
	{
		if (r.root != root || r.exaggeration != exaggeration || r.subjectKnown != known || r.denied != denied)
			continue;
		if (blame ? (r.misattributed && r.fact.subject == blame->actor) : (r.fact.subject == base.fact.subject && r.misattributed == base.misattributed))
			return r.id;
	}
	Rumor v = base;
	v.id = (int)m_Rumors.size();
	v.root = root;
	v.exaggeration = exaggeration;
	v.subjectKnown = known;
	v.denied = denied;
	v.born = now;
	if (blame)
	{
		v.fact.subject = blame->actor;
		v.fact.subjectName = blame->name;
		v.fact.subjectIsPlayer = blame->isPlayer;
		v.misattributed = true;
		v.subjectKnown = true;
	}
	m_Rumors.push_back(v);
	return v.id;
}

int RumorSystem::KnownVersion(int npc, int root) const
{
	const std::vector<Belief>& bs = m_Beliefs[npc];
	for (size_t i = 0; i < bs.size(); ++i)
		if (m_Rumors[bs[i].rumor].root == root)
			return (int)i;
	return -1;
}

bool RumorSystem::NpcKnowsRoot(int npc, int root) const
{
	if (npc < 0 || npc >= (int)m_Beliefs.size())
		return false;
	return KnownVersion(npc, root) >= 0;
}

void RumorSystem::Believe(int npc, int rumor, float belief, double now, bool witnessed, bool forceReplace)
{
	std::vector<Belief>& bs = m_Beliefs[npc];
	const int k = KnownVersion(npc, m_Rumors[rumor].root);
	if (k >= 0)
	{
		// a first-hand account always wins; otherwise the more convincing version replaces the old one
		if (bs[k].witnessed && !witnessed)
			return;
		if (!witnessed && !forceReplace && belief <= bs[k].belief)
			return;
		bs[k] = { rumor, belief, now, witnessed };
		return;
	}
	if ((int)bs.size() >= MAX_BELIEFS)
	{
		// forget the coldest, least believed story
		auto cold = std::min_element(bs.begin(), bs.end(), [&](const Belief& a, const Belief& b) {
			return m_Rumors[a.rumor].heat * a.belief < m_Rumors[b.rumor].heat * b.belief;
		});
		*cold = { rumor, belief, now, witnessed };
		return;
	}
	bs.push_back({ rumor, belief, now, witnessed });
}

int RumorSystem::Report(const RumorFact& fact, const std::vector<std::pair<int, bool>>& witnesses, double now)
{
	const RumorDef* def = m_DB ? m_DB->Find(fact.type) : nullptr;
	if (!def || witnesses.empty())
		return -1;
	// the same kind of deed by the same person in the same place soon after: the story grows instead
	int id = -1;
	for (Rumor& r : m_Rumors)
	{
		if (r.root != r.id || r.def != def || r.fact.subject != fact.subject || r.origin != fact.village)
			continue;
		if (now - r.lastReinforced > 90.0 || r.fact.subjectName != fact.subjectName)
			continue;
		r.fact.count += fact.count;
		r.heat = std::min(1.f, r.heat + def->heat * 0.5f);
		r.lastReinforced = now;
		if (!fact.victimName.empty())
			r.fact.victimName = fact.victimName;
		id = r.id;
		// versions keep the growing count too
		for (Rumor& v : m_Rumors)
			if (v.root == id && v.id != id)
				v.fact.count = r.fact.count;
		break;
	}
	if (id < 0)
		id = NewRumor(def, fact, fact.village, now);
	for (const auto& w : witnesses)
	{
		if (w.first < 0 || w.first >= (int)m_Beliefs.size())
			continue;
		const bool known = w.second || fact.subject < 0;
		const int ver = known ? id : Version(id, 0, false, nullptr, now);
		Believe(w.first, ver, 1.f, now, true);
	}
	return id;
}

int RumorSystem::Gossip(int teller, int listener, double now)
{
	if (teller < 0 || listener < 0 || teller == listener)
		return -1;
	const std::vector<Belief>& tb = m_Beliefs[teller];
	int pick = -1;
	float best = 0.06f;   // cold rumors are not worth retelling
	for (size_t i = 0; i < tb.size(); ++i)
	{
		const Rumor& r = m_Rumors[tb[i].rumor];
		const int lk = KnownVersion(listener, r.root);
		if (lk >= 0)
		{
			const bool canChallenge = r.denied && !m_Rumors[m_Beliefs[listener][lk].rumor].denied && !m_Beliefs[listener][lk].witnessed;
			if (!canChallenge && m_Beliefs[listener][lk].belief >= tb[i].belief * 0.8f)
				continue;
			if (canChallenge && tb[i].belief < m_Beliefs[listener][lk].belief * 0.85f)
				continue;
		}
		const float score = r.heat * tb[i].belief * (tb[i].witnessed ? 1.3f : 1.f);
		if (score > best)
		{
			best = score;
			pick = (int)i;
		}
	}
	if (pick < 0)
		return -1;
	const Belief b = tb[pick];
	// copies: Version() may grow m_Rumors and invalidate references
	const Rumor told = m_Rumors[b.rumor];
	int ver = told.id;
	const int v = m_NpcVillage[teller];
	const float distort = v >= 0 ? m_Villages[v].distort : 0.3f;
	// people who only heard it bend it more than eye witnesses do (rebuttals are not exaggerated further)
	const float p = distort * (b.witnessed ? 0.35f : 0.8f);
	if (!told.denied && Rand01() < p)
	{
		if (!told.subjectKnown && !m_Suspects.empty() && Rand01() < 0.6f)
		{
			// "it must have been that swordsman" — blame an armed adventurer
			const RumorSuspect s = m_Suspects[(size_t)(Rand01() * m_Suspects.size()) % m_Suspects.size()];
			ver = Version(told.id, told.exaggeration, true, &s, now);
			++m_Distortions;
		}
		else if (told.def->exaggerates && told.exaggeration < 3)
		{
			ver = Version(told.id, told.exaggeration + 1, told.subjectKnown, nullptr, now);
			++m_Distortions;
		}
	}
	const float credulity = v >= 0 ? 0.75f + m_Villages[v].distort * 0.3f : 0.85f;
	Believe(listener, ver, std::min(1.f, b.belief * credulity), now, false, told.denied);
	Rumor& root = m_Rumors[told.root];
	root.heat = std::min(1.f, root.heat + 0.015f);   // talking about it keeps it warm
	++m_Retellings;
	return ver;
}

int RumorSystem::Rebut(int npc, int rumor, double now)
{
	if (npc < 0 || npc >= (int)m_Beliefs.size() || rumor < 0 || rumor >= (int)m_Rumors.size())
		return -1;
	const int k = KnownVersion(npc, m_Rumors[rumor].root);
	if (k >= 0 && m_Beliefs[npc][k].witnessed)
		return -1;   // eyewitnesses cannot be talked out of what they saw
	const int ver = Version(rumor, 0, true, nullptr, now, true);
	Believe(npc, ver, 0.92f, now, false, true);
	m_Rumors[m_Rumors[ver].root].heat = std::min(1.f, m_Rumors[m_Rumors[ver].root].heat + 0.05f);
	return ver;
}

void RumorSystem::Admit(int npc, int rumor, double now)
{
	if (npc < 0 || npc >= (int)m_Beliefs.size() || rumor < 0 || rumor >= (int)m_Rumors.size())
		return;
	const int root = m_Rumors[rumor].root;
	Believe(npc, root, 1.f, now, false, true);
	m_Rumors[root].heat *= 0.85f;
}

int RumorSystem::BlameOther(int npc, int rumor, const RumorSuspect& suspect, double now)
{
	if (npc < 0 || npc >= (int)m_Beliefs.size() || rumor < 0 || rumor >= (int)m_Rumors.size())
		return -1;
	const int k = KnownVersion(npc, m_Rumors[rumor].root);
	if (k >= 0 && m_Beliefs[npc][k].witnessed)
		return -1;
	const int ver = Version(rumor, 0, true, &suspect, now, false);
	Believe(npc, ver, 0.85f, now, false, true);
	++m_Distortions;
	return ver;
}

bool RumorSystem::PlayerSpread(int npc, int rumor, double now)
{
	if (npc < 0 || npc >= (int)m_Beliefs.size() || rumor < 0 || rumor >= (int)m_Rumors.size())
		return false;
	const Rumor& r = m_Rumors[rumor];
	const int k = KnownVersion(npc, r.root);
	if (k >= 0 && (m_Beliefs[npc][k].witnessed || m_Beliefs[npc][k].belief >= 0.78f))
		return false;
	Believe(npc, rumor, 0.82f, now, false, r.denied);
	m_Rumors[r.root].heat = std::min(1.f, m_Rumors[r.root].heat + 0.04f);
	++m_Retellings;
	return true;
}

void RumorSystem::Tick(float dt, double now)
{
	(void)now;
	for (Rumor& r : m_Rumors)
	{
		if (r.root != r.id)
			continue;
		const float mem = r.origin >= 0 ? m_Villages[r.origin].memory : 1.f;
		r.heat *= std::exp(-dt * 0.6931f / (HALF_LIFE * std::max(0.2f, mem)));
	}
	// versions follow their root's heat
	for (Rumor& r : m_Rumors)
		if (r.root != r.id)
			r.heat = m_Rumors[r.root].heat;
	m_MoodT += dt;
	if (m_MoodT >= 1.f)
	{
		m_MoodT = 0.f;
		ComputeMoods();
	}
}

float RumorSystem::Awareness(int root, int village) const
{
	int alive = 0, know = 0;
	for (size_t n = 0; n < m_NpcVillage.size(); ++n)
	{
		if (m_NpcVillage[n] != village || !m_NpcAlive[n])
			continue;
		++alive;
		if (KnownVersion((int)n, root) >= 0)
			++know;
	}
	return alive > 0 ? (float)know / alive : 0.f;
}

float RumorSystem::AvgBelief(int root, int village) const
{
	float sum = 0.f;
	int know = 0;
	for (size_t n = 0; n < m_NpcVillage.size(); ++n)
	{
		if (m_NpcVillage[n] != village || !m_NpcAlive[n])
			continue;
		const int k = KnownVersion((int)n, root);
		if (k < 0)
			continue;
		sum += m_Beliefs[n][k].belief;
		++know;
	}
	return know > 0 ? sum / know : 0.f;
}

void RumorSystem::ComputeVillageStats(RumorVillageStats& out) const
{
	const int V = (int)m_Villages.size();
	const int R = (int)m_Rumors.size();
	out.villages = V;
	out.awareness.assign((size_t)R * V, 0.f);
	out.avgBelief.assign((size_t)R * V, 0.f);
	if (V <= 0 || R <= 0)
		return;
	std::vector<int> alive(V, 0);
	std::vector<int> know((size_t)R * V, 0);
	std::vector<float> sum((size_t)R * V, 0.f);
	for (size_t n = 0; n < m_NpcVillage.size(); ++n)
	{
		const int v = m_NpcVillage[n];
		if (v < 0 || v >= V || !m_NpcAlive[n])
			continue;
		++alive[v];
		for (const Belief& b : m_Beliefs[n])
		{
			const int root = m_Rumors[b.rumor].root;
			if (root < 0 || root >= R)
				continue;
			const size_t idx = (size_t)root * V + v;
			++know[idx];
			sum[idx] += b.belief;
		}
	}
	for (int r = 0; r < R; ++r)
	{
		if (m_Rumors[r].root != r)
			continue;
		for (int v = 0; v < V; ++v)
		{
			const size_t idx = (size_t)r * V + v;
			if (alive[v] > 0)
				out.awareness[idx] = (float)know[idx] / alive[v];
			if (know[idx] > 0)
				out.avgBelief[idx] = sum[idx] / know[idx];
		}
	}
}

void RumorSystem::ComputeMoods()
{
	const int V = (int)m_Villages.size();
	for (int v = 0; v < V; ++v)
	{
		const RumorVillage& rv = m_Villages[v];
		VillageMood m;
		m.safety = rv.safety;
		m.cheer = rv.cheer;
		m.trust = rv.trust;
		m.buzz = 0.f;
		int alive = 0;
		for (size_t n = 0; n < m_NpcVillage.size(); ++n)
			if (m_NpcVillage[n] == v && m_NpcAlive[n])
				++alive;
		m.alive = alive;
		if (alive > 0)
		{
			// every version a resident believes counts by how many believe it and how strongly
			std::unordered_map<int, std::pair<int, float>> versions;   // rumor -> (knowers, belief sum)
			for (size_t n = 0; n < m_NpcVillage.size(); ++n)
			{
				if (m_NpcVillage[n] != v || !m_NpcAlive[n])
					continue;
				for (const Belief& b : m_Beliefs[n])
				{
					auto& e = versions[b.rumor];
					++e.first;
					e.second += b.belief;
				}
			}
			for (const auto& kv : versions)
			{
				const Rumor& r = m_Rumors[kv.first];
				const float share = (float)kv.second.first / alive;
				const float avg = kv.second.second / kv.second.first;
				const float size = 1.f + 0.25f * std::min(4, r.fact.count - 1 + r.exaggeration);
				const float w = share * avg * (0.35f + 0.65f * r.heat) * size;
				const float moodScale = r.denied ? 0.45f : 1.f;
				const float trustScale = r.denied ? 0.2f : 1.f;
				m.safety += r.def->safety * w * moodScale;
				m.cheer += r.def->cheer * w * moodScale;
				if (r.fact.subjectIsPlayer && r.subjectKnown)
					m.trust += r.def->trust * w * trustScale;
				m.buzz += r.heat * share * 100.f;
			}
		}
		const int residents = std::max(1, rv.residents);
		m.cheer -= (1.f - std::min(1.f, (float)alive / residents)) * 35.f;
		m.safety = std::min(100.f, std::max(0.f, m.safety));
		m.cheer = std::min(100.f, std::max(0.f, m.cheer));
		m.trust = std::min(100.f, std::max(0.f, m.trust));
		m_Moods[v] = m;
	}
}

std::string RumorSystem::MoodKey(int village) const
{
	const VillageMood& m = m_Moods[village];
	if (m.safety < 28.f)
		return "fear";
	if (m.safety < 45.f || m.buzz > 140.f)
		return "uneasy";
	if (m.cheer > 66.f && m.safety > 60.f)
		return "lively";
	return "calm";
}

std::wstring RumorSystem::MoodLabel(int village) const
{
	const VillageMood& m = m_Moods[village];
	if (m.safety < 28.f)
		return L"흉흉함";
	if (m.safety < 45.f)
		return L"불안";
	if (m.buzz > 140.f)
		return L"술렁임";
	if (m.cheer > 66.f && m.safety > 60.f)
		return L"활기참";
	if (m.cheer < 35.f)
		return L"침울함";
	return L"평온";
}

const Belief* RumorSystem::Hottest(int npc) const
{
	const Belief* best = nullptr;
	float score = 0.03f;
	for (const Belief& b : m_Beliefs[npc])
	{
		const float s = m_Rumors[b.rumor].heat * b.belief * (b.witnessed ? 1.5f : 1.f);
		if (s > score)
		{
			score = s;
			best = &b;
		}
	}
	return best;
}

const Belief* RumorSystem::AboutActor(int npc, int actor) const
{
	const Belief* best = nullptr;
	for (const Belief& b : m_Beliefs[npc])
	{
		const Rumor& r = m_Rumors[b.rumor];
		if (r.subjectKnown && r.fact.subject == actor && (!best || m_Rumors[best->rumor].heat < r.heat))
			best = &b;
	}
	return best;
}

std::wstring RumorSystem::Line(int npc, const Belief& b) const
{
	const Rumor& r = m_Rumors[b.rumor];
	const RumorDef& d = *r.def;
	const std::vector<std::wstring>* set = &d.hearsay;
	std::wstring s;
	if (r.denied)
	{
		if (!d.denied.empty())
			set = &d.denied;
		else
			s = L"{subject}이(가) {place} 일은 오해라며 해명했대요.";
	}
	else if (!r.subjectKnown && !d.unknown.empty())
		set = &d.unknown;
	else if (b.witnessed && !d.witness.empty())
		set = &d.witness;
	else if (r.exaggeration > 0 && !d.exaggerated.empty())
		set = &d.exaggerated;
	if (s.empty())
	{
		if (set->empty())
			return L"";
		s = (*set)[(size_t)(npc * 7 + r.id * 3) % set->size()];
	}
	const int shown = r.fact.count + r.exaggeration * std::max(1, r.fact.count / 2 + 1);
	ReplaceAll(s, L"{subject}", r.fact.subjectName.empty() ? std::wstring(L"웬 외지인") : r.fact.subjectName);
	ReplaceAll(s, L"{victim}", r.fact.victimName.empty() ? std::wstring(L"누군가") : r.fact.victimName);
	ReplaceAll(s, L"{place}", r.fact.placeName.empty() ? std::wstring(L"길목") : r.fact.placeName);
	ReplaceAll(s, L"{count}", CountWord(shown));
	ReplaceAll(s, L"{n}", std::to_wstring(shown));
	return s;
}
