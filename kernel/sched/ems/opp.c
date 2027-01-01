/* SPDX-License-Identifier: GPL-2.0 */
#include <linux/math64.h>
#include "model.h"

static unsigned int ems_interpolate(const struct capacity_state *low,
				    const struct capacity_state *high,
				    unsigned int capacity)
{
	u64 power;

	if (high->cap <= low->cap)
		return 0;

	power = (u64)low->power * (high->cap - capacity) +
		(u64)high->power * (capacity - low->cap);

	return DIV_ROUND_UP_ULL(power, high->cap - low->cap);
}

/*
 * Map an actual CPUFreq OPP onto the existing scheduler energy table.
 * Frequencies below the first legacy capacity row remain visible in the
 * OPP inventory but are marked unmapped; no extrapolation is performed.
 */
void ems_map_opp(const struct ems_group *group, struct ems_opp *opp)
{
	const struct capacity_state *core = group->core.cap_states;
	const struct capacity_state *shared = group->shared.cap_states;
	unsigned int last, capacity, i;

	opp->mapped = false;
	opp->capacity = 0;
	opp->core_power = 0;
	opp->shared_power = 0;

	if (!group->ref_freq || !opp->freq || !group->core.nr_cap_states ||
	    group->core.nr_cap_states != group->shared.nr_cap_states)
		return;

	last = group->core.nr_cap_states - 1;
	capacity = div_u64((u64)core[last].cap * opp->freq, group->ref_freq);
	if (capacity < core[0].cap || capacity > core[last].cap)
		return;

	for (i = 0; i < group->core.nr_cap_states &&
		    core[i].cap < capacity; i++)
		;

	if (i >= group->core.nr_cap_states)
		return;

	if (core[i].cap == capacity) {
		opp->core_power = core[i].power;
		opp->shared_power = shared[i].power;
	} else {
		if (!i)
			return;
		opp->core_power = ems_interpolate(&core[i - 1], &core[i], capacity);
		opp->shared_power = ems_interpolate(&shared[i - 1], &shared[i],
						    capacity);
	}

	opp->capacity = capacity;
	opp->mapped = true;
}
