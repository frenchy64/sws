/******************************************************************************
/ BR_Tempo.cpp
/
/ Copyright (c) 2013-2015 Dominik Martin Drzic
/ http://forum.cockos.com/member.php?u=27094
/ http://github.com/reaper-oss/sws
/
/ Permission is hereby granted, free of charge, to any person obtaining a copy
/ of this software and associated documentation files (the "Software"), to deal
/ in the Software without restriction, including without limitation the rights to
/ use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
/ of the Software, and to permit persons to whom the Software is furnished to
/ do so, subject to the following conditions:
/
/ The above copyright notice and this permission notice shall be included in all
/ copies or substantial portions of the Software.
/
/ THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
/ EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
/ OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
/ NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
/ HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
/ WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
/ FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
/ OTHER DEALINGS IN THE SOFTWARE.
/
******************************************************************************/

#include "stdafx.h"

#include "BR_Tempo.h"
#include "BR_ContinuousActions.h"
#include "BR_EnvelopeUtil.h"
#include "BR_MidiUtil.h"
#include "BR_Misc.h"
#include "BR_MouseUtil.h"
#include "BR_TempoDlg.h"
#include "BR_Util.h"
#include "../SnM/SnM_Util.h"

#include <WDL/localize/localize.h>

/******************************************************************************
* Globals                                                                     *
******************************************************************************/
static HWND g_convertMarkersToTempoWnd = NULL;
static HWND g_selectAdjustTempoWnd = NULL;
static HWND g_tempoShapeWnd = NULL;

/******************************************************************************
* Misc                                                                        *
******************************************************************************/
// Time signature only markers keep their bar position (quarter note count) when the square segment before them changes
static void KeepBarPosition (BR_Envelope& tempoMap, int fromId, int toId, double t0, double b0, double Nt0, double Nb0)
{
	for (int k = fromId; k < toId; ++k)
	{
		double t;
		if (!tempoMap.GetPoint(k, &t, NULL, NULL, NULL))
			break;
		double Nt = Nt0 + (b0 / Nb0) * (t - t0);
		tempoMap.SetPoint(k, &Nt, &Nb0, NULL, NULL);
	}
}

// Quarter note position of points fromId..toId relative to fromId. Segments play at the tempo of the last marker
// that sets tempo before them (square segments)
static vector<double> QNFromAnchor (BR_Envelope& tempoMap, int fromId, int toId, double fromBpm)
{
	vector<double> qn(1, 0.0);
	double t, bpm = fromBpm;
	tempoMap.GetPoint(fromId, &t, NULL, NULL, NULL);
	for (int k = fromId + 1; k <= toId; ++k)
	{
		double tk;
		tempoMap.GetPoint(k, &tk, NULL, NULL, NULL);
		qn.push_back(qn.back() + (tk - t) * bpm / 60);
		t = tk;
		if (tempoMap.IsSetTempo(k))
			tempoMap.GetPoint(k, NULL, &bpm, NULL, NULL);
	}
	return qn;
}

// Time signature only markers are candidates only if allowTimeSigOnly is set and they have a previous marker that sets tempo
static int FindEarliestSelectedTempo (BR_Envelope& tempoMap, bool allowTimeSigOnly)
{
	int earliestId = -1;
	double earliestTime = 0;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		const int id = tempoMap.GetSelected(i);
		double t;
		const bool candidate = tempoMap.IsSetTempo(id) || (allowTimeSigOnly && tempoMap.FindPreviousSetTempo(id) >= 0);
		if (candidate && tempoMap.GetPoint(id, &t, NULL, NULL, NULL) && (earliestId == -1 || t < earliestTime))
		{
			earliestId = id;
			earliestTime = t;
		}
	}
	return earliestId;
}

// Time range covered by the selected tempo markers
static void GetSelectedTempoSpan (BR_Envelope& tempoMap, double& first, double& last)
{
	first = 0;
	last = 0;
	bool found = false;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		double t;
		if (!tempoMap.GetPoint(tempoMap.GetSelected(i), &t, NULL, NULL, NULL))
			continue;
		if (!found || t < first) first = t;
		if (!found || t > last)  last = t;
		found = true;
	}
}

// Creates a time signature only marker at position. It takes its shape from the previous marker that sets tempo. Returns -1 on failure
static int CreateTempoPointAt (BR_Envelope& tempoMap, double position)
{
	const int prevId = tempoMap.FindPrevious(position);
	const int shapeId = tempoMap.IsSetTempo(prevId) ? prevId : tempoMap.FindPreviousSetTempo(prevId);
	int shape = 0; tempoMap.GetPoint(shapeId, NULL, NULL, &shape, NULL);
	return tempoMap.CreatePoint(prevId+1, position, tempoMap.ValueAtPosition(position), shape, 0, false) ? (prevId+1) : (-1);
}

// Id of the tempo marker at position, or a new time signature only marker created there. Returns -1 on failure
static int FindOrCreateTempoAt (BR_Envelope& tempoMap, double position)
{
	const int id = tempoMap.Find(position, MIN_TEMPO_DIST);
	return tempoMap.ValidateId(id) ? id : CreateTempoPointAt(tempoMap, position);
}

// "Move closest * grid line, setting new tempo" actions reuse the user codes of their base action, offset by 10
static int GridActionType (COMMAND_T* ct)
{
	return (int)ct->user % 10;
}

static bool SetsNewTempo (COMMAND_T* ct)
{
	return (int)ct->user >= 10;
}

// Moves point id, which is before anchorId, by timeDiff while anchorId stays in place. Points in between keep their quarter note
// position relative to the anchor and move as a group playing at a single tempo. The square segment before id is retempoed so
// the points before id keep their quarter note position. Time signature only points in that segment keep their position within it
static bool MoveTempoTowardsAnchor (BR_Envelope& tempoMap, int anchorId, int id, double timeDiff, bool checkEditedPoints)
{
	double tP, bP, tM, bM, tA, bA;
	int sP, sM;
	const int prevId = tempoMap.FindPreviousSetTempo(id);
	if (prevId < 0 || !tempoMap.GetPoint(prevId, &tP, &bP, &sP, NULL) || sP != SQUARE)
		return false;
	if (!tempoMap.GetPoint(id, &tM, &bM, &sM, NULL) || sM != SQUARE || !tempoMap.GetPoint(anchorId, &tA, &bA, NULL, NULL))
		return false;
	const bool setsTempo = tempoMap.IsSetTempo(id);
	const bool anchorSetsTempo = tempoMap.IsSetTempo(anchorId);

	// Time signature only anchor keeps playing at the tempo of the previous marker that sets tempo
	double anchorBpm = bA;
	if (!anchorSetsTempo)
	{
		int anchorShape;
		if (!tempoMap.GetPoint(tempoMap.FindPreviousSetTempo(anchorId), NULL, &anchorBpm, &anchorShape, NULL) || anchorShape != SQUARE)
			return false;
	}

	// Quarter notes from the moved point to the anchor, and from the previous marker to the moved point
	const vector<double> qn = QNFromAnchor(tempoMap, id, anchorId, setsTempo ? bM : bP);
	const double qnTotal = qn.back();
	const double qnPrefix = bP * (tM - tP) / 60;

	double Nt = tM + timeDiff;
	if (Nt <= tP || Nt >= tA)
		return false;
	double Nr = qnTotal * 60 / (tA - Nt);
	double NbP = qnPrefix * 60 / (Nt - tP);

	// Points between the moved point and anchor are placed so that their quarter note distance to the anchor is kept
	struct MovedPoint { int id; double position; };
	vector<MovedPoint> group;
	for (int k = id + 1; k < anchorId; ++k)
	{
		int shape;
		if (tempoMap.IsSetTempo(k) && (!tempoMap.GetPoint(k, NULL, NULL, &shape, NULL) || shape != SQUARE))
			return false;
		group.push_back({k, tA - (qnTotal - qn[k - id]) * (tA - Nt) / qnTotal});
	}

	// Time signature only points before the moved point keep their quarter note position from the previous marker
	vector<MovedPoint> prefix;
	for (int k = prevId + 1; k < id; ++k)
	{
		double tk;
		tempoMap.GetPoint(k, &tk, NULL, NULL, NULL);
		prefix.push_back({k, tP + (tk - tP) * bP / NbP});
	}

	// Check if values are legal
	if (checkEditedPoints)
	{
		if (NbP < MIN_BPM || NbP > MAX_BPM || Nr < MIN_BPM || Nr > MAX_BPM) return false;
		if ((Nt-tP) < MIN_TEMPO_DIST || (tA-Nt) < MIN_TEMPO_DIST)            return false;
		for (const MovedPoint& p : group)
			if (!(p.position > Nt && p.position < tA))                       return false;
	}

	// Set previous tempo marker, points before the moved point, the moved point and points in between (all play at Nr)
	tempoMap.SetPoint(prevId, NULL, &NbP, NULL, NULL);
	for (MovedPoint p : prefix)
		tempoMap.SetPoint(p.id, &p.position, NULL, NULL, NULL);
	tempoMap.SetPoint(id, &Nt, &Nr, NULL, NULL);
	if (!setsTempo)
		tempoMap.SetSetsTempo(id, true);
	for (MovedPoint p : group)
		tempoMap.SetPoint(p.id, &p.position, &Nr, NULL, NULL);

	// Time signature only anchor keeps playing at its previous tempo, which is now set by itself
	if (!anchorSetsTempo)
	{
		tempoMap.SetPoint(anchorId, NULL, &anchorBpm, NULL, NULL);
		tempoMap.SetSetsTempo(anchorId, true);
	}
	return true;
}

// Moves point id by timeDiff while anchorId stays in place. Anchor and points in between are treated as time signature only
// when they don't set tempo: they play at the tempo of the previous marker that sets tempo. Points in between keep their
// quarter note position relative to the anchor, and those that set tempo take the tempo of the segment after them
static bool MoveTempoFromAnchor (BR_Envelope& tempoMap, int anchorId, int id, double timeDiff, bool checkEditedPoints, bool matchAnchorBpm = false)
{
	// Get tempo points
	double t1, t2, t3;
	double b1, b2, b3, Nb1, Nb2;
	int s1, s2;

	if (anchorId < 0 || anchorId == id || timeDiff == 0)
		return false;
	if (id < anchorId)
		return MoveTempoTowardsAnchor(tempoMap, anchorId, id, timeDiff, checkEditedPoints);
	if (!tempoMap.GetPoint(id, &t2, &b2, &s2, NULL))
		return false;
	if (!tempoMap.GetPoint(anchorId, &t1, &b1, &s1, NULL))
		return false;
	const bool anchorSetsTempo = tempoMap.IsSetTempo(anchorId);
	const bool setsTempo = tempoMap.IsSetTempo(id);

	// Time signature only anchor plays at the tempo of the previous marker that sets tempo, its stored bpm is ignored
	if (!anchorSetsTempo && !tempoMap.GetPoint(tempoMap.FindPreviousSetTempo(anchorId), NULL, &b1, NULL, NULL))
		return false;

	// Time signature only markers play at the tempo of the previous marker that sets tempo, their stored bpm is ignored
	if (!setsTempo && !tempoMap.GetPoint(tempoMap.FindPreviousSetTempo(id), NULL, &b2, NULL, NULL))
		return false;
	int id3 = tempoMap.FindNextSetTempo(id);
	bool P3 = tempoMap.GetPoint(id3, &t3, &b3, NULL, NULL);
	double Nt2 = t2 + timeDiff;

	// Calculate new value for current point
	if (P3)
	{
		if (s2 == SQUARE) Nb2 = b2*(t3-t2) / (t3-Nt2);
		else              Nb2 = (b2+b3)*(t3-t2) / (t3-Nt2) - b3;
	}
	else
	{
		Nb2 = b2;
		t3 = Nt2 + 1; // t3 is faked so it can pass legality check
	}

	// Calculate new value for anchor
	if (s1 == SQUARE) Nb1 = b1*(t2-t1) / (Nt2-t1);
	else              Nb1 = (b1+b2)*(t2-t1) / (Nt2-t1) - Nb2;

	// A moved marker with no tempo-setting marker after it plays at the new tempo of the square segment before it
	if (matchAnchorBpm && !P3 && s1 == SQUARE)
		Nb2 = Nb1;

	// Points in between keep their quarter note position relative to the anchor
	struct MovedPoint { int id; double position; double value; bool setsTempo; };
	vector<MovedPoint> between;
	vector<double> qn;
	if (s1 == SQUARE)
	{
		qn = QNFromAnchor(tempoMap, anchorId, id, b1);
		for (int k = anchorId + 1; k < id; ++k)
			between.push_back({k, t1 + qn[k - anchorId] * 60 / Nb1, Nb1, tempoMap.IsSetTempo(k)});

		// Tempo setting points in between take the tempo of the segment after them
		for (size_t i = 0; i < between.size(); ++i)
		{
			if (!between[i].setsTempo)
				continue;
			size_t j = i + 1;
			while (j < between.size() && !between[j].setsTempo)
				++j;
			const bool isLast = j == between.size();
			const double nextPosition = isLast ? Nt2 : between[j].position;
			const double nextQN = qn[(isLast ? id : between[j].id) - anchorId];
			between[i].value = (nextQN - qn[between[i].id - anchorId]) * 60 / (nextPosition - between[i].position);
		}
	}

	// Check if values are legal
	if (checkEditedPoints)
	{
		if (Nb2 < MIN_BPM || Nb2 > MAX_BPM || Nb1 < MIN_BPM || Nb1 > MAX_BPM) return false;
		if ((Nt2-t1) < MIN_TEMPO_DIST || (t3 - Nt2) < MIN_TEMPO_DIST)         return false;
		for (const MovedPoint& p : between)
		{
			if (!(p.position > t1 && p.position < Nt2))                          return false;
			if (p.setsTempo && !(p.value >= MIN_BPM && p.value <= MAX_BPM))      return false;
		}
	}

	// Go through previous tempo markers backwards and get new values for linear points (if needed)
	vector<pair<int, double>> prevBpm;
	bool possible = true;
	int direction = 1;
	for (int i = tempoMap.FindPreviousSetTempo(anchorId); i >= 0; i = tempoMap.FindPreviousSetTempo(i))
	{
		double b; int s;
		if (!tempoMap.GetPoint(i, NULL, &b, &s, NULL) || s == SQUARE)
			break;
		else
		{
			double newBpm = b - direction*(Nb1 - b1);
			if (checkEditedPoints)
			{
				if (newBpm <= MAX_BPM && newBpm >= MIN_BPM)
					prevBpm.push_back({i, newBpm});
				else
				{
					possible = false;
					break;
				}
			}
			else
			{
				prevBpm.push_back({i, newBpm});
			}
		}
		direction *= -1;
	}

	if (checkEditedPoints && !possible)
		return false;

	// Set tempo markers before previous (if needed)
	for (size_t i = 0; i < prevBpm.size(); ++i)
		tempoMap.SetPoint(prevBpm[i].first, NULL, &prevBpm[i].second, NULL, NULL);

	// Set anchor, points in between and current point (a time signature only marker that gets moved takes the tempo of its segment)
	tempoMap.SetPoint(anchorId, NULL, &Nb1, NULL, NULL);
	if (!anchorSetsTempo)
		tempoMap.SetSetsTempo(anchorId, true);
	for (MovedPoint p : between)
		tempoMap.SetPoint(p.id, &p.position, &p.value, NULL, NULL);
	tempoMap.SetPoint(id, &Nt2, &Nb2, NULL, NULL);
	if (!setsTempo)
		tempoMap.SetSetsTempo(id, true);

	// Time signature only markers after the current point keep their bar position
	if (s2 == SQUARE)
		KeepBarPosition(tempoMap, id + 1, (id3 == -1) ? tempoMap.CountPoints() : id3, t2, b2, Nt2, Nb2);

	return true;
}

// Moves point relative to the previous marker that sets tempo
static bool MoveTempo (BR_Envelope& tempoMap, int id, double timeDiff, bool checkEditedPoints, bool matchAnchorBpm = false)
{
	return MoveTempoFromAnchor(tempoMap, tempoMap.FindPreviousSetTempo(id), id, timeDiff, checkEditedPoints, matchAnchorBpm);
}

// Moves the selected tempo markers by timeDiff as a group, keeping their relative positions. The tempo marker before the selection
// (or the first marker itself), and unselected tempo markers in between, are anchors. Selected markers all set tempo afterwards.
// Time signature only markers keep their quarter note position relative to the tempo marker before them
static bool MoveSelectedTempo (BR_Envelope& tempoMap, double timeDiff)
{
	vector<int> selected;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
		selected.push_back(tempoMap.GetSelected(i));
	if (selected.size() < 2 || timeDiff == 0)
		return false;

	int first = selected[0];
	int last = selected[0];
	for (int id : selected)
	{
		if (id < first) first = id;
		if (id > last)  last = id;
	}
	const int L = (first == 0) ? 0 : tempoMap.FindPreviousSetTempo(first);
	const int R = tempoMap.FindNextSetTempo(last);
	if (L < 0)
		return false;
	const int end = (R < 0) ? tempoMap.CountPoints() - 1 : R;
	const int n = end - L + 1;

	// The first marker can never move, so it is an anchor even when selected
	auto isMoved = [&](int k) {
		return k != 0 && find(selected.begin(), selected.end(), k) != selected.end();
	};
	auto isTempo = [&](int k) { return k == 0 || isMoved(k) || tempoMap.IsSetTempo(k); };
	auto isFixed = [&](int k) { return isTempo(k) && !isMoved(k); };

	vector<double> t(n), b(n);
	for (int k = L; k <= end; ++k)
	{
		int shape;
		if (!tempoMap.GetPoint(k, &t[k - L], &b[k - L], &shape, NULL))
			return false;
		// Only square markers are supported for now
		if (isTempo(k) && shape != SQUARE)
			return false;
	}

	// Quarter note position of every marker in the span, these are kept as the markers move
	const vector<double> qn = QNFromAnchor(tempoMap, L, end, b[0]);

	vector<double> tn(n);
	for (int k = L; k <= end; ++k)
		tn[k - L] = t[k - L] + (isMoved(k) ? timeDiff : 0);

	// Selected markers can't cross the fixed markers around them
	for (int k = first; k <= last; ++k)
	{
		if (!isMoved(k))
			continue;
		int p = k - 1;
		while (!isFixed(p))
			--p;
		if (tn[k - L] - t[p - L] < MIN_TEMPO_DIST)
			return false;
		int q = k + 1;
		while (q <= end && !isFixed(q))
			++q;
		if (q <= end && t[q - L] - tn[k - L] < MIN_TEMPO_DIST)
			return false;
	}

	// Each tempo marker keeps the quarter notes of its segment, so its bpm follows the new position of the next tempo marker. The
	// last tempo marker in the span keeps its bpm, as the time after it doesn't change
	vector<double> bn(n);
	for (int k = L; k <= end; ++k)
	{
		if (!isTempo(k))
			continue;
		int j = k + 1;
		while (j <= end && !isTempo(j))
			++j;
		if (j > end)
		{
			bn[k - L] = b[k - L];
			continue;
		}
		bn[k - L] = (qn[j - L] - qn[k - L]) * 60 / (tn[j - L] - tn[k - L]);
		if (!(bn[k - L] >= MIN_BPM && bn[k - L] <= MAX_BPM))
			return false;
	}

	// Time signature only markers keep their quarter note position relative to the tempo marker before them
	int prev = L;
	for (int k = L; k <= end; ++k)
	{
		if (isTempo(k))
		{
			prev = k;
			continue;
		}
		tn[k - L] = tn[prev - L] + (qn[k - L] - qn[prev - L]) * 60 / bn[prev - L];
		bn[k - L] = bn[prev - L];
	}

	for (int k = L; k <= end; ++k)
	{
		const bool setsTempo = tempoMap.IsSetTempo(k);
		tempoMap.SetPoint(k, &tn[k - L], &bn[k - L], NULL, NULL);
		if (isMoved(k) && !setsTempo)
			tempoMap.SetSetsTempo(k, true);
	}
	return true;
}

static bool DeleteTempo (int id, bool checkEditedPoints, TrackEnvelope* tempoEnvelope)
{
	if (id < 0)
		return false;

	// Get tempo points
	double t1, t2, t3, t4;
	double b1, b2, b3, b4;
	int s0, s1, s2, s3;
	if (!tempoEnvelope) tempoEnvelope = GetTempoEnv();

	if (!GetEnvelopePoint(tempoEnvelope, id, &t2, &b2, &s2, NULL, NULL))
		return false;

	bool P0 = GetEnvelopePoint(tempoEnvelope, id-2, NULL, NULL, &s0,  NULL, NULL);
	bool P1 = GetEnvelopePoint(tempoEnvelope, id-1, &t1, &b1,   &s1,  NULL, NULL);
	bool P3 = GetEnvelopePoint(tempoEnvelope, id+1, &t3, &b3,   &s3,  NULL, NULL);
	bool P4 = GetEnvelopePoint(tempoEnvelope, id+2, &t4, &b4,   NULL, NULL, NULL);

	// If previous point doesn't exist, fake it
	if (!P0)
		s0 = SQUARE;

	// Get P2-P3 musical length
	double m2 = (s2 == SQUARE) ? b2*(t3-t2) / 240 : (b2+b3)*(t3-t2) / 480;

	// Hold new values
	double Nb1;
	double Nt3, Nb3;
	bool success = true;

	// Calculate new BPM values (and new time position when necessary)
	if (P3)
	{
		if (s0 == SQUARE)
		{
			double m1 = (TimeMap_timeToQN(t2) - TimeMap_timeToQN(t1)) / 4; // in case of partial marker (calculating as m2 would result in effective musical length, but we want the musical length as if partial marker wasn't moved)
			if (s1 == SQUARE) Nb1 = (240*(m1 + m2)) / (t3-t1);
			else              Nb1 = (480*(m1 + m2)) / (t3-t1) - b3;

			// Check new value is legal
			if (checkEditedPoints && (Nb1 > MAX_BPM || Nb1 < MIN_BPM))
				success = false;

			// Next point stays the same
			P3 = false;
		}
		else
		{
			if (P4)
			{
				if (s1 == SQUARE)
				{
					Nt3 = t2 + 240*m2 / b1;
					if (s3 == SQUARE) Nb3 = b3*(t4-t3) / (t4-Nt3);
					else              Nb3 = (b3+b4)*(t4-t3) / (t4-Nt3) - b4;
				}
				else
				{
					if (s3 == SQUARE)
					{
						double f1 = (b1+b2)*(t2-t1) + 480*m2;
						double f2 = b3*(t4-t3);
						double a = b1;
						double b = (a*(t1+t4) + f1+f2) / 2;
						double c = a*(t1*t4) + f1*t4 + f2*t1;
						Nt3 = c / (b + sqrt(pow(b,2) - a*c));
						Nb3 = f2 / (t4 - Nt3);
					}
					else
					{
						double f1 = (b1+b2)*(t2-t1) + 480*m2;
						double f2 = (b3+b4)*(t4-t3);
						double a = b1-b4;
						double b = (a*(t1+t4) + f1+f2) / 2;
						double c = a*(t1*t4) + f1*t4 + f2*t1;
						Nt3 = c / (b + sqrt(pow(b,2) - a*c));
						Nb3 = f2 / (t4 - Nt3) - b4;
					}
				}

				// Check new position is legal
				if (checkEditedPoints && ((Nt3 - t1) < MIN_TEMPO_DIST || (t4 - Nt3) < MIN_TEMPO_DIST))
					success = false;
			}
			else
			{
				if (s1 == SQUARE)
				{
					Nt3 = t2 + 240*m2 / b1;
					Nb3 = b3;
				}
				else
				{
					Nt3 = t3;
					Nb3 = (480*m2 + (b1+b2)*(t2-t1)) / (t3-t1) - b1;
				}

				// Check new position is legal
				if (checkEditedPoints && (Nt3 - t1) < MIN_TEMPO_DIST)
					success = false;
			}

			// Check new value is legal
			if (checkEditedPoints && (Nb3 > MAX_BPM || Nb3 < MIN_BPM))
				success = false;

			// Previous point stays the same
			P1 = false;
		}
	}
	else
	{
		// No surrounding points get edited
		P1 = false;
		P3 = false;
	}

	// Set new BPM and time values
	if (success)
	{
		// Previous point
		if (P1)
			SetEnvelopePoint(tempoEnvelope, id-1, NULL, &Nb1, NULL, NULL, NULL, &g_bTrue);

		// Next point
		if (P3)
			SetEnvelopePoint(tempoEnvelope, id+1, &Nt3, &Nb3, NULL, NULL, NULL, &g_bTrue);

		// Delete point
		DeleteEnvelopePointRange(tempoEnvelope, (t2 - (MIN_TEMPO_DIST * 2)), (t2 + (MIN_TEMPO_DIST * 2)));
	}
	return success;
}

/******************************************************************************
* Commands: Tempo continuous actions                                          *
******************************************************************************/
static BR_Envelope* g_moveGridTempoMap = NULL;
static bool         g_movedGridOnce          = false;
static bool         g_didTempoMapInit        = false;
static bool         g_insertedStretchMarkers = false;

bool MoveGridInit (COMMAND_T* ct, bool init)
{
	static int s_editCursorUndo = 0;

	bool initSuccessful = true;
	if (init)
	{
		const int projgridframe = ConfigVar<int>("projgridframe").value_or(0);
		if ((GridActionType(ct) == 1 || GridActionType(ct) == 2) && projgridframe&1) // frames grid line spacing
		{
			initSuccessful = false;
			static bool s_warnUser = true;
			if (s_warnUser)
			{
				int userAnswer = MessageBox(g_hwndParent, __LOCALIZE("Can't move frame grid because it's attached to time, not beats. Would you like to be warned if it happens again?", "sws_mbox"), __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
				if (userAnswer == IDNO)
					s_warnUser = false;
			}
		}
		else
		{
			ConfigVar<int> undomask("undomask");
			s_editCursorUndo = undomask.value_or(0);
			initSuccessful = PositionAtMouseCursor(true) != -1;
			if (initSuccessful)
				undomask.try_set(ClearBit(s_editCursorUndo, 3));
		}
	}
	else
	{
		ConfigVar<int>("undomask").try_set(s_editCursorUndo);
		delete g_moveGridTempoMap;
		g_moveGridTempoMap = NULL;
	}

	g_movedGridOnce          = false;
	g_didTempoMapInit        = false;
	g_insertedStretchMarkers = false;
	return initSuccessful;
}

static int MoveGridDoUndo (COMMAND_T* ct)
{
	if (!g_movedGridOnce && g_didTempoMapInit)
		RemoveTempoMap();
	return (g_movedGridOnce) ? (UNDO_STATE_TRACKCFG | ((g_insertedStretchMarkers) ? UNDO_STATE_ITEMS : 0)) : (0);
}

static HCURSOR MoveGridCursor (COMMAND_T* ct, int window)
{
	if (window == BR_ContinuousAction::MAIN_ARRANGE || window == BR_ContinuousAction::MAIN_RULER)
		return GetSwsMouseCursor(CURSOR_GRID_WARP);
	else
		return NULL;
}

void MoveGridToMouse (COMMAND_T* ct)
{
	static int    s_lockedId = -1;
	static int    s_anchorId = -1;
	static bool   s_moveSelected = false;
	static double s_lastPosition = 0;

	// Action called for the first time: reset variables and cache tempo map for future calls
	if (!g_moveGridTempoMap)
	{
		s_lockedId = -1;
		s_moveSelected = false;
		s_lastPosition = 0;

		// Make sure tempo map already has at least one point created (for some reason it won't work if creating it directly in chunk)
		if ((GridActionType(ct) == 1 || GridActionType(ct) == 2) && CountTempoTimeSigMarkers(NULL) == 0) // do it only if moving grid lines
		{
			InitTempoMap();
			g_didTempoMapInit = true;
		}

		g_moveGridTempoMap = new (nothrow) BR_Envelope(GetTempoEnv());
		if (!g_moveGridTempoMap || !g_moveGridTempoMap->CountPoints() || g_moveGridTempoMap->IsLocked())
		{
			ContinuousActionStopAll();
			return;
		}

		// Relative to the earliest selected tempo marker, which stays in place. Without one, fall back to moving the closest tempo marker
		s_anchorId = ((int)ct->user == 3) ? (FindEarliestSelectedTempo(*g_moveGridTempoMap, true)) : (-1);

		// Relative to the edit cursor: the tempo marker on it (created if missing) stays in place
		if ((int)ct->user == 5)
		{
			s_anchorId = FindOrCreateTempoAt(*g_moveGridTempoMap, GetCursorPositionEx(NULL));
			if (s_anchorId < 0)
			{
				ContinuousActionStopAll();
				return;
			}
		}
	}

	// Mouse outside the arrange (e.g. over the TCP): hold the marker until the mouse comes back
	double mousePosition = PositionAtMouseCursor(true);
	if (mousePosition == -1)
		return;

	// Find or create the marker to move once, then keep following it until the action ends
	if (s_lockedId < 0)
	{
		double grid;
		int targetId;
		bool selectionMove = false;

		// Find closest grid tempo marker
		if (GridActionType(ct) == 1 || GridActionType(ct) == 2)
		{
			grid = (GridActionType(ct) == 1) ? (GetClosestGridLine(mousePosition)) : (GetClosestMeasureGridLine(mousePosition));
			targetId = g_moveGridTempoMap->Find(grid, MIN_TEMPO_DIST);
		}
		// Find closest tempo marker, or the selected ones which move together as a group
		else
		{
			const int selectedCount = ((int)ct->user == 0) ? g_moveGridTempoMap->CountSelected() : 0;
			selectionMove = selectedCount > 1;
			if (selectionMove)
			{
				// Inside the selected group, it moves relative to the mouse. Outside, its earliest/latest marker jumps to the mouse
				double first, last;
				GetSelectedTempoSpan(*g_moveGridTempoMap, first, last);
				grid = (mousePosition < first) ? first : (mousePosition > last) ? last : mousePosition;
				targetId = 0; // unused for group moves
			}
			else
			{
				targetId = (selectedCount == 1) ? g_moveGridTempoMap->GetSelected(0) : g_moveGridTempoMap->FindClosest(mousePosition);
				if (selectedCount == 0 && targetId == 0)
					++targetId;
				if (!g_moveGridTempoMap->ValidateId(targetId))
					return;
				// Markers before the anchor can't be moved relative to it, unless the anchor is the edit cursor
				if (s_anchorId >= 0 && (targetId == s_anchorId || (targetId < s_anchorId && (int)ct->user != 5)))
					return;
				g_moveGridTempoMap->GetPoint(targetId, &grid, NULL, NULL, NULL);
			}
		}

		// No tempo marker on grid, create it (skip if moving closest tempo marker or a group)
		if (!selectionMove && !g_moveGridTempoMap->ValidateId(targetId))
		{
			const int createdId = CreateTempoPointAt(*g_moveGridTempoMap, grid);
			if (createdId >= 0)
				targetId = createdId;
		}

		// Can't move first tempo marker so ignore this move action and wait for valid mouse position (a group of selected markers can still move)
		if (targetId > 0 || selectionMove)
		{
			s_lockedId = targetId;
			s_moveSelected = selectionMove;
			s_lastPosition = grid;
		}
	}

	if (s_lockedId < 0)
		return;

	// Move locked marker (or the selected group) to the mouse and commit changes
	const double tDiff = mousePosition - s_lastPosition;
	const bool moved = (tDiff != 0) && ((s_anchorId >= 0) ?
		MoveTempoFromAnchor(*g_moveGridTempoMap, s_anchorId, s_lockedId, tDiff, true) :
		(s_moveSelected) ? MoveSelectedTempo(*g_moveGridTempoMap, tDiff) :
		MoveTempo(*g_moveGridTempoMap, s_lockedId, tDiff, true, SetsNewTempo(ct)));
	if (moved)
	{
		if (!g_movedGridOnce)
			g_insertedStretchMarkers = InsertStretchMarkerInAllItems(mousePosition - tDiff, true);

		s_lastPosition = mousePosition;
		g_moveGridTempoMap->Commit();
		g_movedGridOnce = true;
	}
	// Otherwise the move is illegal (e.g. past a neighbouring marker): the marker stays at its last legal position until the mouse comes back
}

void MoveGridToMouseInit ()
{
	//!WANT_LOCALIZE_1ST_STRING_BEGIN:sws_actions
	static COMMAND_T s_commandTable[] =
	{
		{ { DEFACCEL, "SWS/BR: Move selected tempo markers to mouse cursor (perform until shortcut released)" },    "BR_MOVE_CLOSEST_TEMPO_MOUSE", MoveGridToMouse, NULL, 0},
		{ { DEFACCEL, "SWS/BR: Move closest tempo marker to mouse cursor relative to earliest selected tempo marker (perform until shortcut released)" }, "BR_MOVE_CLOSEST_TEMPO_MOUSE_RELATIVE", MoveGridToMouse, NULL, 3},
		{ { DEFACCEL, "SWS/BR: Move closest tempo marker to mouse cursor relative to edit cursor (perform until shortcut released)" }, "BR_MOVE_CLOSEST_TEMPO_MOUSE_EDIT_CURSOR", MoveGridToMouse, NULL, 5},
		{ { DEFACCEL, "SWS/BR: Move closest grid line to mouse cursor (perform until shortcut released)" },         "BR_MOVE_GRID_TO_MOUSE",       MoveGridToMouse, NULL, 1},
		{ { DEFACCEL, "SWS/BR: Move closest measure grid line to mouse cursor (perform until shortcut released)" }, "BR_MOVE_M_GRID_TO_MOUSE",     MoveGridToMouse, NULL, 2},
		{ { DEFACCEL, "SWS/BR: Move closest grid line to mouse cursor, setting new tempo (perform until shortcut released)" }, "BR_MOVE_GRID_TO_MOUSE_SET_TEMPO", MoveGridToMouse, NULL, 11},
		{ { DEFACCEL, "SWS/BR: Move closest measure grid line to mouse cursor, setting new tempo (perform until shortcut released)" }, "BR_MOVE_M_GRID_TO_MOUSE_SET_TEMPO", MoveGridToMouse, NULL, 12},
		{ {}, LAST_COMMAND}
	};
	//!WANT_LOCALIZE_1ST_STRING_END

	int i = -1;
	while(s_commandTable[++i].id != LAST_COMMAND)
		ContinuousActionRegister(new BR_ContinuousAction(&s_commandTable[i], MoveGridInit, MoveGridDoUndo, MoveGridCursor));
}

/******************************************************************************
* Commands: Tempo                                                             *
******************************************************************************/
void MoveGridToEditPlayCursor (COMMAND_T* ct)
{
	// Find cursor immediately (in case of playback we want the most accurate position)
	const int action = GridActionType(ct);
	bool doPlayCursor = (action == 1 || action == 3) && IsPlaying(NULL);
	double cursor =  (doPlayCursor) ? (GetPlayPositionEx(NULL)) : (GetCursorPositionEx(NULL));

	PreventUIRefresh(1);

	// In case tempo map has no tempo points
	bool didTempoMapInit = false;
	if (CountTempoTimeSigMarkers(NULL) == 0)
	{
		InitTempoMap();
		didTempoMapInit = true;
	}

	BR_Envelope tempoMap(GetTempoEnv());

	// Prevent play cursor from jumping
	ConfigVar<int> seekmodes("seekmodes");
	const int originalSeekmodes = seekmodes.value_or(0);
	if (action == 1 || action == 3)
		seekmodes.try_set(ClearBit(originalSeekmodes, 5));

	// Find closest grid
	double grid = 0;
	if      (action == 0 || action == 1) grid = GetClosestGridLine(cursor);
	else if (action == 2 || action == 3) grid = GetClosestMeasureGridLine(cursor);
	else if (action == 4)                grid = GetClosestLeftSideGridLine(cursor);
	else                                 grid = GetClosestRightSideGridLine(cursor);
	int targetId = tempoMap.Find(grid, MIN_TEMPO_DIST);

	// No tempo marker on grid, create it
	if (!tempoMap.ValidateId(targetId))
	{
		int prevId  = tempoMap.FindPrevious(grid);
		double value = tempoMap.ValueAtPosition(grid);
		int shape;
		tempoMap.GetPoint(prevId, NULL, NULL, &shape, NULL);
		tempoMap.CreatePoint(prevId+1, grid, value, shape, 0, false);
		targetId = prevId+1;
	}
	double tDiff = cursor - grid;

	// Commit changes and warn user if needed
	bool success = false;
	if (tDiff != 0)
	{
		if (MoveTempo(tempoMap, targetId, tDiff, true, SetsNewTempo(ct)))
		{
			InsertStretchMarkerInAllItems(grid, true);
			if (tempoMap.Commit())
			{
				// Restore edit cursor only if moving to it
				if (!doPlayCursor)
					SetEditCurPos2(NULL, cursor, false, false);
				Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG, -1);
				success = true;
			}
		}
		else
		{
			static bool s_warnUser = true;
			if (s_warnUser && !tempoMap.IsLocked())
			{
				int userAnswer = MessageBox(g_hwndParent, __LOCALIZE("Moving grid failed because some tempo markers would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
				if (userAnswer == IDNO)
					s_warnUser = false;
			}
		}
	}
	if (!success && didTempoMapInit)
		RemoveTempoMap();

	PreventUIRefresh(-1);
	seekmodes.try_set(originalSeekmodes);
}

void MoveTempo (COMMAND_T* ct)
{
	BR_Envelope tempoMap(GetTempoEnv());
	if (!tempoMap.CountPoints())
		return;

	const bool toCursor = (int)ct->user == 3 || (int)ct->user == 4;
	double cursor = GetCursorPositionEx(NULL);
	double tDiff = 0;
	int targetId = -1;
	int anchorId = -1;

	// Find tempo marker closest to the edit cursor
	if (toCursor)
	{
		targetId = tempoMap.FindClosest(cursor);
		if (targetId == 0) ++targetId;
		if (!tempoMap.ValidateId(targetId))
			return;

		double cTime; tempoMap.GetPoint(targetId, &cTime, NULL, NULL, NULL);
		tDiff = cursor - cTime;
	}

	// Just get time difference for selected points
	else
	{
		if ((int)ct->user == 2 || (int)ct->user == -2)
			tDiff = 1 / GetHZoomLevel() * (double)ct->user / 2;
		else
			tDiff = (double)ct->user/10000;
	}

	if (tDiff == 0)
		return;

	// Relative mode: the earliest selected tempo marker stays in place and anchors the move
	if ((int)ct->user == 4)
	{
		anchorId = FindEarliestSelectedTempo(tempoMap, false);
		if (anchorId < 0 || anchorId >= targetId)
			return;
	}

	// Loop through selected points
	int skipped = 0;
	int count = (targetId != -1) ? (1) : (tempoMap.CountSelected());
	for (int i = 0; i < count; ++i)
	{
		int id = (toCursor) ? (targetId) : (tempoMap.GetSelected(i));
		if (id > 0) // skip first point
		{
			const bool moved = (anchorId != -1) ? MoveTempoFromAnchor(tempoMap, anchorId, id, tDiff, true) : MoveTempo(tempoMap, id, tDiff, true);
			skipped += (moved) ? (0) : (1);
		}
	}

	// Commit changes
	PreventUIRefresh(1); // prevent jumpy cursor
	if (tempoMap.Commit())
	{
		if (toCursor)
			SetEditCurPos2(NULL, cursor, false, false); // always keep cursor position when moving to closest tempo marker
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG, -1);
	}
	PreventUIRefresh(-1);

	// Warn user if some points weren't processed
	static bool s_warnUser = true;
	if (s_warnUser && skipped != 0 && !tempoMap.IsLocked())
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), __LOCALIZE_VERFMT("%d of the selected points didn't get processed because some points would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), skipped);
		int userAnswer = MessageBox(g_hwndParent, buffer, __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
		if (userAnswer == IDNO)
			s_warnUser = false;
	}
}

void EditTempo (COMMAND_T* ct)
{
	// Get tempo map
	BR_Envelope tempoMap(GetTempoEnv());
	if (!tempoMap.CountSelected())
		return;

	// Get values and type of operation to be performed
	bool percentage = false;
	double diff;
	if (GetFirstDigit((int)ct->user) == 1)
		diff = (double)ct->user / 1000;
	else
	{
		diff = (double)ct->user / 200000;
		percentage = true;
	}

	// Loop through selected points and perform BPM calculations
	int skipped = 0;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		int id = tempoMap.GetSelected(i);

		// Hold new values for selected and surrounding points
		double Nt1, Nt3, Nb1, Nb3;
		vector<double> selPos;
		vector<double> selBpm;

		///// CURRENT POINT /////
		/////////////////////////

		// Get all consequentially selected points into a vector with their new values. In case
		// there is consequential selection, middle musical position of a transition between first
		// and last selected point will preserve it's time position (where possible)
		int offset = 0;
		if (tempoMap.GetSelection(id+1))
		{
			// Store new values for selected points into vectors
			double musicalMiddle = 0;
			vector<double> musicalLength;
			while (true)
			{
				// Once unselected point is encountered, break
				if (!tempoMap.GetSelection(id+offset))
				{
					--offset;    // since this point is not taken into account, correct offset

					i += offset; // in case of consequential selection, points are treated as
					break;       // one big transition, so skip them all
				}

				// Get point currently in the loop and surrounding points
				double t0, t1, t2, b0, b1, b2;
				int s0, s1;
				bool P0 = tempoMap.GetPoint(id+offset-1, &t0, &b0, &s0, NULL);
				tempoMap.GetPoint(id+offset,   &t1, &b1, &s1, NULL);
				tempoMap.GetPoint(id+offset+1, &t2, &b2, NULL, NULL);

				// Get musical length for every transition but the last
				double mLen = 0;
				if (tempoMap.GetSelection(id+offset+1))
				{
					if (s1 == SQUARE)
						mLen = b1*(t2-t1) / 240;
					else
						mLen = (b1+b2)*(t2-t1) / 480;
				}
				musicalMiddle += mLen;

				// Get new BPM
				double bpm = b1 + (percentage ? (b1*diff) : (diff));
				if (bpm < MIN_BPM)
					bpm = MIN_BPM;
				else if (bpm > MAX_BPM)
					bpm = MAX_BPM;

				// Get new position (special case for the first point)
				double position;
				if (!offset)
				{
					if (P0 && s0 == LINEAR)
						position = (t1*(b0+b1) + t0*(bpm-b1)) / (b0 + bpm);
					else
						position = t1;
				}
				else
				{
					if (s0 == LINEAR)
						position = (480*musicalLength.back() + selPos.back()*(bpm + selBpm.back())) / (bpm + selBpm.back());
					else
						position = (240*musicalLength.back() + selPos.back()*selBpm.back()) / selBpm.back();
				}

				// Store new values
				selPos.push_back(position);
				selBpm.push_back(bpm);
				musicalLength.push_back(mLen);
				++offset;
			}

			// Find time position of musical middle and move all point so time position
			// of musical middle is preserved (only if previous point exists)
			musicalMiddle /= 2;
			if (tempoMap.GetPoint(id-1, NULL, NULL, NULL, NULL))
			{
				double temp = 0;
				for (int i = 0; i < (int)selPos.size()-1; ++i)
				{
					temp += musicalLength[i];
					if (temp >= musicalMiddle)
					{
						// Get length between the points that contain musical middle
						double len = musicalMiddle - (temp-musicalLength[i]);

						// Find original time position of musical middle
						double t0, t1, b0, b1; int s0;
						tempoMap.GetPoint(id+i,   &t0, &b0, &s0, NULL);
						tempoMap.GetPoint(id+i+1, &t1, &b1, NULL, NULL);
						double prevPos = t0 + CalculatePositionAtMeasure(b0, (s0 == 1 ? b0 : b1), t1-t0, len);

						// Find new time position of musical middle
						double newPos = t0 + CalculatePositionAtMeasure(selBpm[i], (s0 == 1 ? selBpm[i] : selBpm[i+1]), selPos[i+1] - selPos[i], len);

						// Reset time positions of selected points
						double diff = newPos - prevPos;
						for (size_t i = 0; i < selPos.size(); ++i)
							selPos[i] -= diff;
						break;
					}
				}
			}
		}
		else
		{
			// Get selected point
			double t, b;
			tempoMap.GetPoint(id, &t, &b, NULL, NULL);

			// Get new BPM
			b += (percentage) ? (b*diff) : (diff);
			if (b < MIN_BPM)
				b = MIN_BPM;
			else if (b > MAX_BPM)
				b = MAX_BPM;

			// Store it
			selPos.push_back(t);
			selBpm.push_back(b);
		}

		///// PREVIOUS POINT /////
		//////////////////////////

		// Get points before selected points
		double t0, t1, b0, b1;
		int s0, s1;
		bool P0 = tempoMap.GetPoint(id-2, &t0, &b0, &s0, NULL);
		bool P1 = tempoMap.GetPoint(id-1, &t1, &b1, &s1, NULL);

		if (P1)
		{
			// Get first selected point (old and new)
			double t2, b2;
			tempoMap.GetPoint(id, &t2, &b2, NULL, NULL);
			double Nb2 = selBpm.front();
			double Nt2 = selPos.front();

			// If point behind previous doesn't exist, fake it as square
			if (!P0)
				s0 = SQUARE;

			// Calculate new value and position for previous point
			if (!P0 || s0 == SQUARE)
			{
				if (s1 == SQUARE)
				{
					Nt1 = t1;
					Nb1 = b1*(t2-t1) / (Nt2-Nt1);
				}
				else
				{
					Nt1 = t1;
					Nb1 = (b1+b2)*(t2-t1) / (Nt2-Nt1) - Nb2;
				}
			}
			else
			{
				if (s1 == SQUARE)
				{
					double f1 = (b0+b1) *(t1-t0);
					double f2 = b1*(t2-t1);
					double a = b0;
					double b = (a*(t0+Nt2) + f1+f2) / 2;
					double c = a*(t0*Nt2) + f1*Nt2 + f2*t0;
					Nt1 = c / (b + sqrt(pow(b,2) - a*c));
					Nb1 = f2 / (Nt2 - Nt1);
				}
				else
				{
					double f1 = (b0+b1)*(t1-t0);
					double f2 = (b1+b2)*(t2-t1);
					double a = b0 - Nb2;
					double b = (a*(t0+Nt2) + f1+f2) / 2;
					double c = a*(t0*Nt2) + f1*Nt2 + f2*t0;
					Nt1 = c / (b + sqrt(pow(b,2) - a*c));
					Nb1 = f2 / (Nt2 - Nt1) - Nb2;
				}
			}

			// If point behind previous doesn't exist, fake it's position so it can pass legality check
			if (!P0)
				t0 = Nt1 - 1;

			// Check new value is legal
			if (Nb1 > MAX_BPM || Nb1 < MIN_BPM)
				SKIP(skipped, offset+1);
			if ((Nt1-t0) < MIN_TEMPO_DIST || (Nt2 - Nt1) < MIN_TEMPO_DIST)
				SKIP(skipped, offset+1 );
		}

		///// NEXT POINT /////
		//////////////////////

		// Get points after selected points
		double t3, t4, b3, b4;
		int s3;
		bool P3 = tempoMap.GetPoint(id+offset+1, &t3, &b3, &s3, NULL);
		bool P4 = tempoMap.GetPoint(id+offset+2, &t4, &b4, NULL, NULL);

		if (P3)
		{
			// Get last selected point (old and new)
			double t2, b2; int s2;
			tempoMap.GetPoint(id+offset, &t2, &b2, &s2, NULL);
			double Nb2 = selBpm.back();
			double Nt2 = selPos.back();

			// Calculate new value and position for next point
			if (s2 == SQUARE)
			{
				if (P4)
				{
					if (s3 == SQUARE)
					{
						Nt3 = (b2*(t3-t2) + Nb2*Nt2) / Nb2;
						Nb3 = b3*(t4-t3) / (t4-Nt3);
					}
					else
					{
						Nt3 = (b2*(t3-t2) + Nb2*Nt2) / Nb2;
						Nb3 = (b3+b4)*(t4-t3) / (t4-Nt3) - b4;
					}
				}
				else
				{
					Nt3 = (b2*(t3-t2) + Nb2*Nt2) / Nb2;
					Nb3 = b3;
				}
			}
			else
			{
				if (P4)
				{
					if (s3 == SQUARE)
					{
						double f1 = (b2+b3)*(t3-t2);
						double f2 = b3*(t4-t3);
						double a = Nb2;
						double b = (a*(Nt2+t4) + f1+f2) / 2;
						double c = a*(Nt2*t4) + f1*t4 + f2*Nt2;
						Nt3 = c / (b + sqrt(pow(b,2) - a*c));
						Nb3 = f2 / (t4-Nt3);
					}
					else
					{
						double f1 = (b2+b3)*(t3-t2);
						double f2 = (b3+b4)*(t4-t3);
						double a = Nb2 - b4;
						double b = (a*(Nt2+t4) + f1+f2) / 2;
						double c = a*(Nt2*t4) + f1*t4 + f2*Nt2;
						Nt3 = c / (b + sqrt(pow(b,2) - a*c));
						Nb3 = f2 / (t4-Nt3) - b4;
					}
				}
				else
				{
					Nt3 = t3;
					Nb3 = (b2+b3)*(t3-t2) / (Nt3-Nt2) - Nb2;
				}
			}

			// If point after the next doesn't exist fake it's position so it can pass legality check
			if (!P4)
				t4 = Nt3 + 1;

			// Check new value is legal
			if (Nb3 > MAX_BPM || Nb3 < MIN_BPM)
				SKIP(skipped, offset+1);
			if ((Nt3-Nt2) < MIN_TEMPO_DIST || (t4 - Nt3) < MIN_TEMPO_DIST)
				SKIP(skipped, offset+1);
		}

		///// SET BPM /////
		///////////////////

		// Previous point
		if (P1)
			tempoMap.SetPoint(id-1, &Nt1, &Nb1, NULL, NULL);

		// Current point(s)
		for (int i = 0; i < (int)selPos.size(); ++i)
			tempoMap.SetPoint(id+i, &selPos[i], &selBpm[i], NULL, NULL);

		// Next point
		if (P3)
			tempoMap.SetPoint(id+offset+1, &Nt3, &Nb3, NULL, NULL);
	}

	// Commit changes
	if (tempoMap.Commit())
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG, -1);

	// Warn user if some points weren't processed
	static bool s_warnUser = true;
	if (s_warnUser && skipped != 0 && tempoMap.CountSelected() > 1 && !tempoMap.IsLocked())
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), __LOCALIZE_VERFMT("%d of the selected points didn't get processed because some points would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), skipped);
		int userAnswer = MessageBox(g_hwndParent ,buffer, __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
		if (userAnswer == IDNO)
			s_warnUser = false;
	}
}

void EditTempoGradual (COMMAND_T* ct)
{
	// Get tempo map
	BR_Envelope tempoMap(GetTempoEnv());
	if (!tempoMap.CountSelected())
		return;

	// Get values and type of operation to be performed
	bool percentage = false;
	double diff;
	if (GetFirstDigit((int)ct->user) == 1)
		diff = (double)ct->user / 1000;
	else
	{
		diff = (double)ct->user / 200000;
		percentage = true;
	}

	// Loop through selected points and perform BPM calculations
	int skipped = 0;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		int id = tempoMap.GetSelected(i);

		// Hold new values for selected and next point
		double Nb1, Nt1;
		vector<double> selPos;
		vector<double> selBpm;

		///// CURRENT POINT /////
		/////////////////////////

		// Store new values for selected points into vectors
		int offset = 0;
		while (true)
		{
			// Get point currently in the loop and points surrounding it
			double t0, t1, t2, b0, b1, b2;
			int s0, s1;
			bool P0 = tempoMap.GetPoint(id+offset-1, &t0, &b0, &s0, NULL);
			tempoMap.GetPoint(id+offset,   &t1, &b1, &s1, NULL);
			tempoMap.GetPoint(id+offset+1, &t2, &b2, NULL, NULL);

			// If square or not selected, break
			if (s1 == SQUARE || !tempoMap.GetSelection(id+offset))
			{
				// If breaking on the first selected point, don't adjust i (so for loop doesn't go backwards).
				i += (offset == 0) ? (0) : (offset-1);
				--offset; // since this point is not taken into account, correct offset
				break;
			}

			// Get new BPM
			double bpm = b1 + ((percentage) ? (b1*diff) : (diff));
			if (bpm < MIN_BPM)
				bpm = MIN_BPM;
			else if (bpm > MAX_BPM)
				bpm = MAX_BPM;

			// Get new position (special case for the first point)
			double position;
			if (offset == 0)
			{
				if (P0 && s0 == LINEAR)
				{
					position = (t1*(b0+b1) + t0*(bpm-b1)) / (b0 + bpm); // first point moves but the one before it
					if (position - t0 < MIN_TEMPO_DIST)                 // doesn't so check if their distance is legal
						break;
				}
				else
					position = t1;
			}
			else
				position = ((b0+b1)*(t1-t0) + selPos.back() * (selBpm.back() + bpm)) / (selBpm.back() + bpm);

			// Store new values
			selPos.push_back(position);
			selBpm.push_back(bpm);
			++offset;
		}

		// Check for illegal position/no linear points encountered (in that case offset is -1 so skipped won't change)
		if (!selPos.size())
			SKIP(skipped, offset+1);

		///// NEXT POINT /////
		//////////////////////

		// Get points after the last selected point
		double t1, t2;
		double b1, b2;
		int s2;
		bool P1 = tempoMap.GetPoint(id+offset+1, &t1, &b1, &s2, NULL);
		bool P2 = tempoMap.GetPoint(id+offset+2, &t2, &b2, NULL, NULL);

		// Calculate new value and position for the next point
		if (P1)
		{
			// Get last selected tempo point (old and new)
			double Nb0 = selBpm.back();
			double Nt0 = selPos.back();
			double t0, b0;
			tempoMap.GetPoint(id+offset, &t0, &b0, NULL, NULL);

			if (P2)
			{
				if (s2 == SQUARE)
				{
					double f1 = (b0+b1)*(t1-t0);
					double f2 = b1*(t2-t1);
					double a = Nb0;
					double b = (a*(Nt0+t2) + f1+f2) / 2;
					double c = a*(Nt0*t2) + f1*t2 + f2*Nt0;
					Nt1 = c / (b + sqrt(pow(b,2) - a*c));
					Nb1 = f2 / (t2-Nt1);
				}
				else
				{
					double f1 = (b0+b1)*(t1-t0);
					double f2 = (b1+b2)*(t2-t1);
					double a = Nb0 - b2;
					double b = (a*(Nt0+t2) + f1+f2) / 2;
					double c = a*(Nt0*t2) + f1*t2 + f2*Nt0;
					Nt1 = c / (b + sqrt(pow(b,2) - a*c));
					Nb1 = f2 / (t2-Nt1) - b2;
				}
			}
			else
			{
				Nt1 = t1;
				Nb1 = (b0+b1)*(t1-t0) / (t1-Nt0) - Nb0;
			}

			// If points after selected point don't exist, fake them
			if (!P1)
				Nt1 = Nt0 + 1;
			if (!P2)
				t2 = Nt1 + 1;

			// Check new value is legal
			if (Nb1 > MAX_BPM || Nb1 < MIN_BPM)
				SKIP(skipped, offset+1);
			if ((Nt1-Nt0) < MIN_TEMPO_DIST || (t2 - Nt1) < MIN_TEMPO_DIST)
				SKIP(skipped, offset+1);
		}

		///// SET NEW BPM /////
		///////////////////////

		// Current point(s)
		for (int i = 0; i < (int)selPos.size(); ++i)
			tempoMap.SetPoint(id+i, &selPos[i], &selBpm[i], NULL, NULL);

		// Next point
		if (P1)
			tempoMap.SetPoint(id+offset+1, &Nt1, &Nb1, NULL, NULL);
	}

	// Commit changes
	if (tempoMap.Commit())
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG, -1);

	// Warn user if some points weren't processed
	static bool s_warnUser = true;
	if (s_warnUser && skipped != 0 && tempoMap.CountSelected() > 1 && !tempoMap.IsLocked())
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), __LOCALIZE_VERFMT("%d of the selected points didn't get processed because some points would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), skipped);
		int userAnswer = MessageBox(g_hwndParent ,buffer, __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
		if (userAnswer == IDNO)
			s_warnUser = false;
	}
}

void DeleteTempo (COMMAND_T* ct)
{
	TrackEnvelope* tempoMap = GetTempoEnv();
	if (IsLockingActive()) // EnvVis is using chunks so before that check if locking is even active
	{
		if (IsLocked(((EnvVis(tempoMap, NULL)) ? TRACK_ENV : TEMPO_MARKERS)))
			return;
	}

	PreventUIRefresh(1);

	int skipped = 0;
	int offset  = 0;
	int count   = CountEnvelopePoints(tempoMap);
	for (int i = 1; i < count; ++i)
	{
		bool selected;
		int id = i - offset;
		GetEnvelopePoint(tempoMap, id, NULL, NULL, NULL, NULL, &selected);
		if (selected)
		{
			if (DeleteTempo(id, true, tempoMap)) ++offset;
			else                                 ++skipped;
		}
	}

	if (offset > 0)
	{
		Envelope_SortPoints(tempoMap);
		UpdateTempoTimeline();
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG, -1);
	}
	PreventUIRefresh(-1);

	// Warn user if some points weren't processed
	static bool s_warnUser = true;
	if (s_warnUser && skipped != 0)
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), __LOCALIZE_VERFMT("%d of the selected points didn't get processed because some points would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), skipped);
		int userAnswer = MessageBox(g_hwndParent, buffer, __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
		if (userAnswer == IDNO)
			s_warnUser = false;
	}
}

void DeleteTempoPreserveItems (COMMAND_T* ct)
{
	BR_Envelope tempoMap(GetTempoEnv());
	if (!tempoMap.CountSelected() || tempoMap.IsLocked()) // BR_Envelope does check for locking, but since we're dealing with items too check here
		return;

	// Get items' position info and set their timebase to time
	vector<BR_MidiItemTimePos> items;
	double firstMarker;
	tempoMap.GetPoint(tempoMap.GetSelected(0), &firstMarker, NULL, NULL, NULL);

	const int itemCount = ((int)ct->user) ? CountSelectedMediaItems(NULL) : CountMediaItems(NULL);
	items.reserve(itemCount);
	for (int i = 0; i < itemCount; ++i)
	{
		MediaItem* item = ((int)ct->user) ? GetSelectedMediaItem(NULL, i) : GetMediaItem(NULL, i);
		double itemEnd = GetMediaItemInfo_Value(item, "D_POSITION") + GetMediaItemInfo_Value(item, "D_LENGTH");
		if (itemEnd >= firstMarker)
		{
			items.push_back(BR_MidiItemTimePos(item));
			SetMediaItemInfo_Value(item, "C_BEATATTACHMODE", 0);
		}
	}

	// Readjust unselected tempo markers if needed
	const int timeBase = ConfigVar<int>("tempoenvtimelock").value_or(0);
	if (timeBase != 0)
	{
		double offset = 0;
		for (int i = 0; i < tempoMap.CountConseq(); ++i)
		{
			int startId, endId;
			tempoMap.GetConseq(i, &startId, &endId);
			if (startId == 0 && (++startId > endId)) continue; // skip first point

			double t0, t1, b0, b1; int s0;
			tempoMap.GetPoint(startId - 1, &t0, &b0, &s0, NULL);

			if (tempoMap.GetPoint(endId + 1, &t1, &b1, NULL, NULL))
			{
				t0 -= offset; // last unselected point before next selection - readjust position to original (earlier iterations moved it)

				int startMeasure, endMeasure, num, den;
				double startBeats = TimeMap2_timeToBeats(NULL, t0, &startMeasure, &num, NULL, &den);
				double endBeats   = TimeMap2_timeToBeats(NULL, t1, &endMeasure, NULL, NULL, NULL);
				double beatCount = endBeats - startBeats + num * (endMeasure - startMeasure);

				if (s0 == SQUARE)
					offset += (t0 + (240*beatCount) / (den * b0))        - t1;  // num and den can actually be different because some of tempo markers with time signatures
				else                                                            // could have been scheduled for deletion but reaper does it in the same manner so leave it
					offset += (t0 + (480*beatCount) / (den * (b0 + b1))) - t1;

				while (!tempoMap.GetSelection(++endId) && endId < tempoMap.CountPoints())
				{
					double t;
					tempoMap.GetPoint(endId, &t, NULL, NULL, NULL);
					t += offset;
					tempoMap.SetPoint(endId, &t, NULL, NULL, NULL);
				}
			}
		}
	}

	// Delete selected tempo markers
	int idOffset = 0;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		int id = tempoMap.GetSelected(i) - idOffset;
		if (id != 0) // skip first point
		{
			tempoMap.DeletePoint(id);
			++idOffset;
		}
	}

	// Commit tempo map and restore position info
	PreventUIRefresh(1);
	if (tempoMap.Commit())
	{
		for (size_t i = 0; i < items.size(); ++i)
			items[i].Restore();
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG | UNDO_STATE_ITEMS, -1);
	}
	PreventUIRefresh(-1);
}

void TempoAtGrid (COMMAND_T* ct)
{
	BR_Envelope tempoMap(GetTempoEnv());
	if (!tempoMap.CountSelected())
		return;

	Undo_BeginBlock2(NULL);
	vector<double> gridLines;
	int count = tempoMap.CountPoints()-1;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		// Get tempo points
		int id = tempoMap.GetSelected(i);
		double t0, t1, b0, b1;
		int s0;

		tempoMap.GetPoint(id, &t0, &b0, &s0, NULL);
		tempoMap.GetPoint(id+1, &t1, &b1, NULL, NULL);

		// If last tempo point is selected, fake second point as if it's at the end of project (markers and regions included)
		if (id == count)
		{
			b1 = b0;
			t1 = EndOfProject(true, true);
		}

		// "fake" bpm for second point (needed for CalculateTempoAtPosition)
		if (s0 == SQUARE)
			b1 = b0;

		double gridLine = t0;
		while (true)
		{
			gridLine = GetNextGridDiv(gridLine);
			if (gridLine < t1 - (MIN_GRID_DIST/2))
			{
				if (tempoMap.CreatePoint(tempoMap.CountPoints(), gridLine, CalculateTempoAtPosition(b0, b1, t0, t1, gridLine), s0, 0, false))
					gridLines.push_back(gridLine);
			}
			else
				break;
		}
	}

	bool stretchMarkersInserted = InsertStretchMarkersInAllItems(gridLines);
	tempoMap.Commit();
	Undo_EndBlock2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG | ((stretchMarkersInserted) ? UNDO_STATE_ITEMS : 0));
}

void SelectMovePartialTimeSig (COMMAND_T* ct)
{
	PreventUIRefresh(1);

	// always work with tempo timbase beats when running these actions
	ConfigVarOverride<int> tempoTimeBase("tempoenvtimelock", 1);

	bool update = false;
	BR_Envelope tempoMap(GetTempoEnv());
	for (int i = 1; i < tempoMap.CountPoints(); ++i) // skip first
	{
		double partialDiff = 0;
		bool timeSig, partial;
		if (tempoMap.GetTimeSig(i, &timeSig, &partial, NULL, NULL) && timeSig && partial)
		{
			double position, prevPosition;
			GetTempoTimeSigMarker(NULL, i,     &position,     NULL, NULL, NULL, NULL, NULL, NULL); // don't get/set position through BR_Envelope
			GetTempoTimeSigMarker(NULL, i - 1, &prevPosition, NULL, NULL, NULL, NULL, NULL, NULL); // since tempo map may get changed during the loop

			double absQN = TimeMap_timeToQN_abs(NULL, position) - TimeMap_timeToQN_abs(NULL, prevPosition);
			double QN    = TimeMap_timeToQN(position)           - TimeMap_timeToQN(prevPosition);
			partialDiff = absQN - QN;
		}


		if ((int)ct->user == 0)
		{
			if (abs(partialDiff) > MIN_TIME_SIG_PARTIAL_DIFF) tempoMap.SetSelection(i, true);
			else                                              tempoMap.SetSelection(i, false);
		}
		else if ((int)ct->user == 1)
		{
			if (abs(partialDiff) > MIN_TIME_SIG_PARTIAL_DIFF && tempoMap.GetSelection(i))
			{
				double beat, bpm;
				int measure, num, den;
				bool linear;
				GetTempoTimeSigMarker(NULL, i, NULL, &measure, &beat, &bpm, &num, &den, &linear);
				SetTempoTimeSigMarker(NULL, i, -1, measure, 0, bpm, num, den, linear);
				update = true;
			}
		}
		else
		{
			if (abs(partialDiff) > MIN_TIME_SIG_PARTIAL_DIFF && tempoMap.GetSelection(i))
			{
				double position, bpm, beat;
				int measure, num, den;
				bool linear;
				GetTempoTimeSigMarker(NULL, i, &position, &measure, &beat, &bpm, &num, &den, &linear);
				double positionAbsQN = TimeMap_timeToQN_abs(NULL, position);

				SetTempoTimeSigMarker(NULL, i, -1, measure, 0, bpm, num, den, linear); // first reset partial time sig to original position

				position = TimeMap_QNToTime_abs(NULL, positionAbsQN);
				double nextGridDiv = GetNextGridDiv(position);
				double prevGridDiv = GetPrevGridDiv(nextGridDiv);

				double prevPosition;
				GetTempoTimeSigMarker(NULL, i - 1, &prevPosition, NULL, NULL, NULL, NULL, NULL, NULL);

				double closestGridDiv = (prevGridDiv <= prevPosition) ? nextGridDiv : GetClosestVal(position, prevGridDiv, nextGridDiv);
				beat = TimeMap2_timeToBeats(NULL, closestGridDiv, &measure, NULL, NULL, NULL);
				SetTempoTimeSigMarker(NULL, i, -1, measure, beat, bpm, num, den, linear);

				update = true;
			}
		}
	}

	if (tempoMap.Commit() || update)
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG, -1);

	PreventUIRefresh(-1);
	UpdateTimeline();
}

void TempoShapeLinear (COMMAND_T* ct)
{
	// Get tempo map
	BR_Envelope tempoMap (GetTempoEnv());
	if (!tempoMap.CountSelected())
		return;

	// Get splitting options
	double splitRatio;
	bool split = GetTempoShapeOptions(&splitRatio);

	// Loop through selected points and perform BPM calculations
	int skipped = 0;
	int count = tempoMap.CountPoints()-1;
	vector<double> stretchMarkers;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		int id = tempoMap.GetSelected(i);

		// Skip selected point if already linear
		double t0, b0; int s0;
		tempoMap.GetPoint(id, &t0, &b0, &s0, NULL);
		if (s0 == LINEAR)
			continue;
		else
			s0 = LINEAR;

		// Get next point
		double t1, b1; bool P1;
		if (id < count) // since we're creating points at the end of tempo map, this will let us know if we are dealing with the last point
			P1 = tempoMap.GetPoint(id+1, &t1, &b1, NULL, NULL);
		else
			P1 = false;

		// Create middle point(s) if needed
		if (P1 && b0 != b1)
		{
			// Get middle point's position and BPM
			double position, bpm, measure = b0*(t1-t0) / 240;
			CalculateMiddlePoint(&position, &bpm, measure, t0, t1, b0, b1);

			// Don't split middle point
			if (!split)
			{
				// Check if value and position is legal, if not, skip
				if (bpm>=MIN_BPM && bpm<=MAX_BPM && (position-t0)>=MIN_TEMPO_DIST && (t1-position)>=MIN_TEMPO_DIST)
				{
					if (tempoMap.CreatePoint(tempoMap.CountPoints(), position, bpm, LINEAR, 0, false))
					{
						stretchMarkers.push_back(t0);

						double t0_QN = TimeMap_timeToQN_abs(NULL, t0);
						double t1_QN = TimeMap_timeToQN_abs(NULL, t1);
						stretchMarkers.push_back(TimeMap_QNToTime_abs(NULL, (t0_QN + t1_QN) / 2));

						stretchMarkers.push_back(t1);
					}
				}
				else
					SKIP(skipped, 1);
			}

			// Split middle point
			else
			{
				double position1, position2, bpm1, bpm2;
				CalculateSplitMiddlePoints(&position1, &position2, &bpm1, &bpm2, splitRatio, measure, t0, position, t1, b0, bpm, b1);

				// Check if value and position is legal, if not, skip
				if (bpm1>=MIN_BPM && bpm1<=MAX_BPM && bpm2>=MIN_BPM && bpm2<=MAX_BPM && (position1-t0)>=MIN_TEMPO_DIST && (position2-position1)>=MIN_TEMPO_DIST && (t1-position2)>=MIN_TEMPO_DIST)
				{
					stretchMarkers.push_back(t0);

					double t0_QN = TimeMap_timeToQN_abs(NULL, t0);
					double t1_QN = TimeMap_timeToQN_abs(NULL, t1);
					double lenHalfQ = (t1_QN - t0_QN) / 2;

					if (tempoMap.CreatePoint(tempoMap.CountPoints(), position1, bpm1, LINEAR, 0, false))
						stretchMarkers.push_back(TimeMap_QNToTime_abs(NULL, lenHalfQ * (1 - splitRatio) + t0_QN));
					if (tempoMap.CreatePoint(tempoMap.CountPoints(), position2, bpm2, LINEAR, 0, false))
						stretchMarkers.push_back(TimeMap_QNToTime_abs(NULL, lenHalfQ * (splitRatio) + t0_QN + lenHalfQ));

					stretchMarkers.push_back(t1);
				}
				else
					SKIP(skipped, 1);
			}
		}

		// Change shape of the selected point
		tempoMap.SetPoint(id, NULL, NULL, &s0, NULL);
	}

	// Commit changes
	bool stretchMarkersInserted = InsertStretchMarkersInAllItems(stretchMarkers);
	if (tempoMap.Commit() || stretchMarkersInserted)
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG | ((stretchMarkersInserted) ? UNDO_STATE_ITEMS : 0), -1);

	// Warn user if some points weren't processed
	static bool s_warnUser = true;
	if (s_warnUser && skipped != 0 && !tempoMap.IsLocked())
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), __LOCALIZE_VERFMT("%d of the selected points didn't get processed because some points would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), skipped);
		int userAnswer = MessageBox(g_hwndParent, buffer, __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
		if (userAnswer == IDNO)
			s_warnUser = false;
	}
}

void TempoShapeSquare (COMMAND_T* ct)
{
	// Get tempo map
	BR_Envelope tempoMap (GetTempoEnv());
	if (!tempoMap.CountSelected())
		return;

	// Get splitting options
	double splitRatio;
	bool split = GetTempoShapeOptions(&splitRatio);

	// Loop through selected points and perform BPM calculations
	int skipped = 0;
	int count = tempoMap.CountPoints()-1;
	vector<double> stretchMarkers;
	for (int i = 0; i < tempoMap.CountSelected(); ++i)
	{
		int id = tempoMap.GetSelected(i);

		// Skip selected point if already square
		double t1, b1; int s1;
		tempoMap.GetPoint(id, &t1, &b1, &s1, NULL);
		if (s1 == SQUARE)
			continue;
		else
			s1 = SQUARE;

		// Get next point
		double b2; bool P2;
		if (id < count) // since we're creating points at the end of tempo map, check if dealing with the last point
			P2 = tempoMap.GetPoint(id+1, NULL, &b2, NULL, NULL);
		else
			P2 = false;

		// Get previous point
		double t0, b0; int s0;
		bool P0 = tempoMap.GetPoint(id-1, &t0, &b0, &s0, NULL);

		// Get new bpm of selected point
		double Nb1;
		if (P2 && b1 != b2)
			Nb1 = (b1+b2) / 2;
		else
			Nb1 = b1;

		// Check if new bpm is legal, if not, skip
		if (Nb1 < MIN_BPM || Nb1 > MAX_BPM)
			SKIP(skipped, 1);

		///// SET NEW SHAPE /////
		/////////////////////////

		// Create middle point(s) is needed
		if (P0 && s0 == LINEAR && P2 && Nb1 != b2)
		{
			// Get middle point's position and BPM
			double position, bpm = 120, measure = (b0+b1)*(t1-t0) / 480;
			CalculateMiddlePoint(&position, &bpm, measure, t0, t1, b0, Nb1);

			// Don't split middle point
			if (!split)
			{
				if (bpm <= MAX_BPM && bpm >= MIN_BPM && (position-t0) >= MIN_TEMPO_DIST && (t1-position) >= MIN_TEMPO_DIST)
				{
					if (tempoMap.CreatePoint(tempoMap.CountPoints(), position, bpm, LINEAR, 0, false))
					{
						stretchMarkers.push_back(t0);

						double t0_QN = TimeMap_timeToQN_abs(NULL, t0);
						double t1_QN = TimeMap_timeToQN_abs(NULL, t1);
						stretchMarkers.push_back(TimeMap_QNToTime_abs(NULL, (t0_QN + t1_QN) / 2));

						stretchMarkers.push_back(t1);
					}
				}
				else
					SKIP(skipped, 1);
			}

			// Split middle point
			else
			{
				double position1, position2, bpm1, bpm2;
				CalculateSplitMiddlePoints(&position1, &position2, &bpm1, &bpm2, splitRatio, measure, t0, position, t1, b0, bpm, Nb1);

				if (bpm1>=MIN_BPM && bpm1<=MAX_BPM && bpm2>=MIN_BPM && bpm2<=MAX_BPM && (position1-t0)>=MIN_TEMPO_DIST && (position2-position1)>=MIN_TEMPO_DIST && (t1-position2)>=MIN_TEMPO_DIST)
				{
					stretchMarkers.push_back(t0);

					double t0_QN = TimeMap_timeToQN_abs(NULL, t0);
					double t1_QN = TimeMap_timeToQN_abs(NULL, t1);
					double lenHalfQ = (t1_QN - t0_QN) / 2;

					if (tempoMap.CreatePoint(tempoMap.CountPoints(), position1, bpm1, LINEAR, 0, false))
						stretchMarkers.push_back(TimeMap_QNToTime_abs(NULL, lenHalfQ * (1 - splitRatio) + t0_QN));
					if (tempoMap.CreatePoint(tempoMap.CountPoints(), position2, bpm2, LINEAR, 0, false))
						stretchMarkers.push_back(TimeMap_QNToTime_abs(NULL, lenHalfQ * (splitRatio)+t0_QN + lenHalfQ));

					stretchMarkers.push_back(t1);
				}
				else
					SKIP(skipped, 1);
			}
		}

		// Change shape of the selected point
		tempoMap.SetPoint(id, NULL, &Nb1, &s1, NULL);
	}

	// Commit changes
	bool stretchMarkersInserted = InsertStretchMarkersInAllItems(stretchMarkers);
	if (tempoMap.Commit() || stretchMarkersInserted)
		Undo_OnStateChangeEx2(NULL, SWS_CMD_SHORTNAME(ct), UNDO_STATE_TRACKCFG | ((stretchMarkersInserted) ? UNDO_STATE_ITEMS : 0), -1);

	// Warn user if some points weren't processed
	static bool s_warnUser = true;
	if (s_warnUser && skipped != 0 && !tempoMap.IsLocked())
	{
		char buffer[512];
		snprintf(buffer, sizeof(buffer), __LOCALIZE_VERFMT("%d of the selected points didn't get processed because some points would end up with illegal BPM or position. Would you like to be warned if it happens again?", "sws_mbox"), skipped);
		int userAnswer = MessageBox(g_hwndParent, buffer, __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNO);
		if (userAnswer == IDNO)
			s_warnUser = false;
	}
}

void OpenTempoWiki (COMMAND_T*)
{
	ShellExecute(NULL, "open", "http://wiki.cockos.com/wiki/index.php/Tempo_manipulation_with_SWS", NULL, NULL, SW_SHOWNORMAL);
}

/******************************************************************************
* Dialogs                                                                     *
******************************************************************************/
void ConvertMarkersToTempoDialog (COMMAND_T* ct)
{
	if (!g_convertMarkersToTempoWnd)
	{
		// Detect timebase
		bool cancel = false;
		ConfigVar<int> timebase("itemtimelock");
		if (timebase && *timebase != 0)
		{
			int answer = MessageBox(g_hwndParent, __LOCALIZE("Project timebase is not set to time. Do you want to set it now?","sws_DLG_166"), __LOCALIZE("SWS/BR - Warning", "sws_mbox"), MB_YESNOCANCEL);
			if      (answer == 6) *timebase = 0;
			else if (answer == 2) cancel = true;
		}

		if (!cancel)
			g_convertMarkersToTempoWnd = CreateDialog(g_hInst, MAKEINTRESOURCE(IDD_BR_MARKERS_TO_TEMPO), g_hwndParent, ConvertMarkersToTempoProc);
	}
	else
	{
		DestroyWindow(g_convertMarkersToTempoWnd);
		g_convertMarkersToTempoWnd = NULL;
	}


	RefreshToolbar(NamedCommandLookup("_SWS_BRCONVERTMARKERSTOTEMPO"));
}

void SelectAdjustTempoDialog (COMMAND_T* ct)
{
	if (!g_selectAdjustTempoWnd)
		g_selectAdjustTempoWnd = CreateDialog(g_hInst, MAKEINTRESOURCE(IDD_BR_SELECT_ADJUST_TEMPO), g_hwndParent, SelectAdjustTempoProc);
	else
	{
		DestroyWindow(g_selectAdjustTempoWnd);
		g_selectAdjustTempoWnd = NULL;
	}

	RefreshToolbar(NamedCommandLookup("_SWS_BRADJUSTSELTEMPO"));
}

void RandomizeTempoDialog (COMMAND_T* ct)
{
	DialogBox(g_hInst, MAKEINTRESOURCE(IDD_BR_RANDOMIZE_TEMPO), g_hwndParent, RandomizeTempoProc);
}

void TempoShapeOptionsDialog (COMMAND_T* ct)
{
	if (!g_tempoShapeWnd)
		g_tempoShapeWnd = CreateDialog(g_hInst, MAKEINTRESOURCE(IDD_BR_TEMPO_SHAPE_OPTIONS), g_hwndParent, TempoShapeOptionsProc);
	else
	{
		DestroyWindow(g_tempoShapeWnd);
		g_tempoShapeWnd = NULL;
	}
	RefreshToolbar(NamedCommandLookup("_BR_TEMPO_SHAPE_OPTIONS"));
}

int IsConvertMarkersToTempoVisible (COMMAND_T* ct)
{
	return !!g_convertMarkersToTempoWnd;
}

int IsSelectAdjustTempoVisible (COMMAND_T* ct)
{
	return !!g_selectAdjustTempoWnd;
}

int IsTempoShapeOptionsVisible (COMMAND_T* ct)
{
	return !!g_tempoShapeWnd;
}
