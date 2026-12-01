#include "stdafx.h"
#include "DialogueView.h"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "Ui.h"

using namespace Ui;

namespace
{
	const float TYPE_SPEED = 40.f;   // typewriter chars per second

	const SpeakerInfo SPEAKERS[] = {
		{ "elder", L"이장 박정만", L"이장님", "elder", Color::Rgb(66, 104, 156) },
		{ "sohee", L"한소희", L"소희", "sohee", Color::Rgb(70, 136, 98) },
		{ "deokbae", L"김덕배", L"덕배", "deokbae", Color::Rgb(162, 110, 52) },
		{ "sunja", L"정순자 할머니", L"순자 할머니", "sunja", Color::Rgb(196, 98, 138) },
		{ "kid", L"동네 꼬마 민준", L"민준", "kid", Color::Rgb(200, 84, 66) },
		{ "woman", L"이웃 주민 지영", L"지영", "woman", Color::Rgb(108, 88, 152) },
		{ "man", L"우체부 박씨", L"박씨", "man", Color::Rgb(80, 124, 92) },
		// the named neighbours of the other four villages
		{ "daeho", L"벌목 반장 강대호", L"강 반장", "daeho", Color::Rgb(122, 92, 58) },
		{ "malsun", L"어부댁 오말순", L"말순 아주머니", "malsun", Color::Rgb(64, 118, 172) },
		{ "geumbok", L"황금상단 황금복", L"황 사장", "geumbok", Color::Rgb(176, 128, 52) },
		{ "hunjang", L"서당 훈장 권도윤", L"훈장님", "hunjang", Color::Rgb(116, 104, 146) },
	};

	const wchar_t* ToneLabel(const std::string& tone)
	{
		if (tone == "friendly") return L"다정하게";
		if (tone == "polite") return L"예의 바르게";
		if (tone == "deny") return L"해명";
		if (tone == "admit") return L"인정";
		if (tone == "blame") return L"전가";
		if (tone == "spread") return L"소문 전하기";
		if (tone == "shop") return L"상점";
		if (tone == "talk") return L"대화";
		if (tone == "close") return L"닫기";
		if (tone == "quest") return L"부탁";
		return L"무뚝뚝하게";
	}

	Color ToneColor(const std::string& tone)
	{
		if (tone == "friendly") return Color::Rgb(226, 104, 132);
		if (tone == "polite") return Color::Rgb(86, 136, 206);
		if (tone == "deny") return Color::Rgb(82, 148, 212);
		if (tone == "admit") return Color::Rgb(206, 132, 68);
		if (tone == "blame") return Color::Rgb(152, 102, 196);
		if (tone == "spread") return Color::Rgb(176, 114, 208);
		if (tone == "shop") return Color::Rgb(74, 158, 108);
		if (tone == "talk") return Color::Rgb(86, 136, 206);
		if (tone == "close") return Color::Rgb(112, 114, 128);
		if (tone == "quest") return Color::Rgb(214, 156, 52);
		return Color::Rgb(122, 124, 138);
	}
}

const SpeakerInfo* FindSpeaker(const std::string& id)
{
	for (const SpeakerInfo& s : SPEAKERS)
		if (id == s.id)
			return &s;
	return nullptr;
}

float DialogueView::TextWidth(bool portrait) const
{
	return (m_Ctx.r->Width() - 48.f - 44.f) - TextX(portrait);
}

void DialogueView::Start(const std::string& nodeId)
{
	const DialogueNode* node = m_Ctx.dialogues.Find(nodeId);
	if (!node)
	{
		std::cout << "Missing dialogue node: " << nodeId << "\n";
		return;
	}
	m_BoxT = Active() ? m_BoxT : 0.f;
	m_PortraitKey.clear();
	m_Name.clear();
	m_Redirected = true;
	Show(node);
}

void DialogueView::StartLine(const std::string& speaker, const std::wstring& name, const Color& plate, const std::string& face,
	const std::wstring& text, const std::string& next)
{
	m_Line = DialogueNode();
	m_Line.id = "_line";
	m_Line.speaker = speaker;
	m_Line.face = face.empty() ? "normal" : face;
	m_Line.text = text;
	m_Line.next = next;
	m_BoxT = Active() ? m_BoxT : 0.f;
	m_PortraitKey.clear();
	m_Name = name;
	m_Plate = plate;
	m_Redirected = true;
	Show(&m_Line);
}

void DialogueView::StartNode(const DialogueNode& node, const std::wstring& name, const Color& plate)
{
	m_Line = node;
	if (m_Line.id.empty())
		m_Line.id = "_node";
	if (m_Line.face.empty())
		m_Line.face = "normal";
	m_BoxT = Active() ? m_BoxT : 0.f;
	m_PortraitKey.clear();
	m_Name = name;
	m_Plate = plate;
	m_Redirected = true;
	Show(&m_Line);
}

void DialogueView::Close()
{
	m_Node = nullptr;
	m_Name.clear();
	m_PortraitKey.clear();
	m_Redirected = true;
}

void DialogueView::Show(const DialogueNode* node)
{
	if (!node)
	{
		Close();
		return;
	}
	m_Node = node;
	m_Reveal = 0.f;
	m_Choice = 0;
	m_ChoiceAnim = 0.f;
	m_ChoiceShowT = 0.f;
	m_NodeT = 0.f;

	const SpeakerInfo* sp = FindSpeaker(node->speaker);
	const std::string portrait = (sp && sp->portrait[0]) ? sp->portrait : "";
	std::string key = portrait.empty() ? "" : portrait + "_" + node->face;
	if (!key.empty() && !m_Ctx.portraits.Find(key))
		key = m_Ctx.portraits.Find(portrait + "_normal") ? portrait + "_normal" : "";   // not rendered yet: plate only
	const std::string prevSpeaker = m_PortraitKey.substr(0, m_PortraitKey.find('_'));
	if (portrait != prevSpeaker)
		m_PortraitT = 0.f;   // a new speaker slides in; a changed expression just swaps
	m_PortraitKey = key;

	m_Lines = m_Ctx.text.Wrap(node->text, TextWidth(!key.empty()));
	m_Total = 0;
	for (const std::wstring& l : m_Lines)
		m_Total += (int)l.size();
	if (onShow)
		onShow(*node);
}

void DialogueView::Update(float dt)
{
	if (!m_Node)
		return;
	Input& in = m_Ctx.input;
	m_Time += dt;
	m_NodeT += dt;
	m_BoxT += dt;
	m_PortraitT += dt;
	if (m_Reveal < m_Total)
		m_Reveal = std::min((float)m_Total, m_Reveal + dt * TYPE_SPEED);
	const bool done = m_Reveal >= m_Total;
	const int n = (int)m_Node->choices.size();
	if (done && n > 0)
	{
		m_ChoiceShowT += dt;
		m_ChoiceAnim += dt;
		if (in.Pressed(Input::Up))
		{
			m_Choice = (m_Choice + n - 1) % n;
			m_ChoiceAnim = 0.f;
		}
		if (in.Pressed(Input::Down))
		{
			m_Choice = (m_Choice + 1) % n;
			m_ChoiceAnim = 0.f;
		}
	}
	if (in.Pressed(Input::Cancel) && n == 0)
	{
		Close();
		return;
	}
	if (in.Pressed(Input::Confirm) && m_NodeT > 0.12f)
	{
		if (!done)
			m_Reveal = (float)m_Total;
		else if (n > 0)
		{
			if (m_ChoiceShowT > 0.25f)
			{
				const DialogueChoice c = m_Node->choices[m_Choice];
				m_Redirected = false;
				if (onChoose)
					onChoose(c);
				if (!m_Redirected)
				{
					m_Name.clear();
					Show(m_Ctx.dialogues.Find(c.next));
				}
			}
		}
		else if (!m_Node->next.empty())
		{
			m_Name.clear();
			Show(m_Ctx.dialogues.Find(m_Node->next));
		}
		else
			Close();
	}
}

void DialogueView::Draw()
{
	if (!m_Node)
		return;
	Renderer* r = m_Ctx.r;
	Font& text = m_Ctx.text;
	Font& textBold = m_Ctx.textBold;
	Font& small = m_Ctx.small;
	Font& smallBold = m_Ctx.smallBold;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float px = 48.f, pw = W - 96.f, ph = 212.f;
	const float boxIn = EaseOut(m_BoxT / 0.25f);
	const float py = H - ph - 26.f + (1.f - boxIn) * 30.f;
	const bool portrait = !m_PortraitKey.empty();
	const SpeakerInfo* sp = FindSpeaker(m_Node->speaker);

	PanelStyle dim;
	dim.radius = 0.f;
	dim.fillTop = Color(0.f, 0.f, 0.f, 0.f);
	dim.fillBottom = Color(0.02f, 0.02f, 0.05f, 0.6f);
	dim.shadow.a = 0.f;
	r->DrawPanel(0.f, H * 0.4f, W, H * 0.6f, dim, boxIn);

	if (portrait)
	{
		const Sprite* ps = m_Ctx.portraits.Get(m_PortraitKey);
		const float e = EaseOut(m_PortraitT / 0.3f);
		m_Ctx.portraits.Draw(r, ps, px + 190.f - (1.f - e) * 50.f, py + 66.f, Color(1.f, 1.f, 1.f, e * boxIn), false, 0.92f);
	}

	PanelStyle box;
	box.radius = 18.f;
	box.fillTop = Color(0.13f, 0.13f, 0.20f, 0.95f);
	box.fillBottom = Color(0.07f, 0.07f, 0.12f, 0.97f);
	box.border = Color(0.95f, 0.82f, 0.54f, 0.9f);
	box.borderWidth = 2.f;
	box.shadow = Color(0.f, 0.f, 0.f, 0.5f);
	box.shadowSize = 16.f;
	box.shadowOffsetY = 6.f;
	box.highlight = 0.07f;
	r->DrawPanel(px, py, pw, ph, box, boxIn);
	PanelStyle inner;
	inner.radius = 13.f;
	inner.fillTop = inner.fillBottom = Color(0.f, 0.f, 0.f, 0.f);
	inner.border = Color(1.f, 1.f, 1.f, 0.07f);
	inner.borderWidth = 1.f;
	inner.shadow.a = 0.f;
	r->DrawPanel(px + 6.f, py + 6.f, pw - 12.f, ph - 12.f, inner, boxIn);

	const float tx = TextX(portrait);
	const std::wstring name = !m_Name.empty() ? m_Name : (sp ? std::wstring(sp->name) : std::wstring());
	const Color plateColor = !m_Name.empty() || !sp ? m_Plate : sp->plate;
	if (!name.empty())
	{
		const float nw = textBold.Measure(name) + 44.f;
		PanelStyle plate;
		plate.radius = 12.f;
		plate.fillTop = Lighten(plateColor, 0.15f);
		plate.fillBottom = Color(plateColor.r * 0.8f, plateColor.g * 0.8f, plateColor.b * 0.8f);
		plate.border = Color(1.f, 0.93f, 0.76f, 0.9f);
		plate.borderWidth = 2.f;
		plate.shadowSize = 6.f;
		plate.shadowOffsetY = 3.f;
		plate.highlight = 0.12f;
		r->DrawPanel(tx - 16.f, py - 22.f, nw, 44.f, plate, boxIn);
		textBold.DrawShadowed(name, tx + 6.f, TextTop(textBold, py - 22.f, 44.f), Fade(Color(1.f, 1.f, 1.f), boxIn),
			Color(0.f, 0.f, 0.f, 0.35f * boxIn), 2.f);
	}

	const Color textColor = !name.empty() ? INK : Color(0.93f, 0.90f, 0.80f);
	float ty = py + (!name.empty() ? 40.f : 34.f);
	int remaining = (int)m_Reveal;
	for (const std::wstring& line : m_Lines)
	{
		const int n = std::min(remaining, (int)line.size());
		if (n > 0)
			text.DrawShadowed(line, tx, ty, Fade(textColor, boxIn), Color(0.f, 0.f, 0.f, 0.45f * boxIn), 2.f, n);
		remaining -= (int)line.size();
		ty += text.LineHeight();
	}

	const bool done = m_Reveal >= m_Total;
	const int n = (int)m_Node->choices.size();
	if (done && n == 0)
	{
		const float b = std::sin(m_Time * 5.f) * 3.f;
		textBold.Draw(L"▼", px + pw - 52.f, py + ph - 46.f + b, GOLD);
	}
	if (done && n > 0)
	{
		const std::wstring hint = L"W/S 선택 · SPACE 결정";
		small.Draw(hint, px + pw - 44.f - small.Measure(hint), py + ph - 38.f, Color(0.75f, 0.74f, 0.72f, 0.9f));

		// wide enough for the longest reply: tone chip + text + padding
		float cw = 640.f;
		for (const DialogueChoice& c : m_Node->choices)
			cw = std::max(cw, 28.f + smallBold.Measure(ToneLabel(c.tone)) + 20.f + text.Measure(c.text) + 32.f);
		cw = std::min(cw, W - 56.f - 90.f);
		const float ch = 58.f, gap = 10.f;
		const float cx = W - 56.f - cw;
		const float cy0 = py - 40.f - n * (ch + gap);
		for (int i = 0; i < n; ++i)
		{
			const DialogueChoice& c = m_Node->choices[i];
			const bool sel = i == m_Choice;
			const float appear = EaseOut((m_ChoiceShowT - i * 0.06f) / 0.25f);
			if (appear <= 0.f)
				continue;
			const float slide = sel ? EaseOut(m_ChoiceAnim / 0.18f) * 14.f : 0.f;
			const float x = cx - slide + (1.f - appear) * 30.f;
			const float y = cy0 + i * (ch + gap);

			PanelStyle st;
			st.radius = 14.f;
			if (sel)
			{
				st.fillTop = Color::Rgb(255, 238, 190, 0.98f);
				st.fillBottom = Color::Rgb(244, 204, 124, 0.98f);
				st.border = Color::Rgb(150, 96, 38);
				st.borderWidth = 2.f;
				st.highlight = 0.25f;
			}
			else
			{
				st.fillTop = Color(0.13f, 0.13f, 0.20f, 0.90f);
				st.fillBottom = Color(0.08f, 0.08f, 0.13f, 0.92f);
				st.border = Color(1.f, 1.f, 1.f, 0.16f);
				st.borderWidth = 1.5f;
			}
			st.shadow = Color(0.f, 0.f, 0.f, 0.4f);
			st.shadowSize = 8.f;
			st.shadowOffsetY = 3.f;
			r->DrawPanel(x, y, cw, ch, st, appear);

			const std::wstring tone = ToneLabel(c.tone);
			const float tw = smallBold.Measure(tone) + 20.f;
			PanelStyle chip;
			chip.radius = 13.f;
			const Color tc = ToneColor(c.tone);
			chip.fillTop = Lighten(tc, 0.1f);
			chip.fillBottom = tc;
			chip.shadow.a = 0.f;
			r->DrawPanel(x + 14.f, y + 14.f, tw, 26.f, chip, appear);
			smallBold.Draw(tone, x + 24.f, TextTop(smallBold, y + 14.f, 26.f), Color(1.f, 1.f, 1.f, appear));

			const Color ct = sel ? Color::Rgb(62, 38, 20) : INK;
			text.Draw(c.text, x + 28.f + tw, TextTop(text, y, ch), Fade(ct, appear));
			if (sel)
				textBold.Draw(L"▶", x - 30.f, TextTop(textBold, y, ch), Fade(GOLD, appear));
		}
	}
}
