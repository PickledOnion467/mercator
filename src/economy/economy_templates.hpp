#pragma once
#include "system_state.hpp"

namespace economy {

template<typename F>
void for_each_new_factory(sys::state& state, dcon::state_instance_id s, F&& func) {
	for(auto st_con : state.world.state_instance_get_state_building_construction(s)) {
		if(!st_con.get_is_upgrade()) {
			func(new_factory{factory_construction_progress(state, st_con), st_con.get_type().id});
		}
	}
}

template<typename F>
void for_each_upgraded_factory(sys::state& state, dcon::state_instance_id s, F&& func) {
	for(auto st_con : state.world.state_instance_get_state_building_construction(s)) {
		if(st_con.get_is_upgrade()) {
			func(upgraded_factory{factory_construction_progress(state, st_con), st_con.get_type().id});
		}
	}
}

} // namespace economy
