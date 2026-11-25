#include "parsers.hpp"

namespace parsers {
template<typename C>
basic_object_a parse_basic_object_a(token_generator& gen, error_handler& err, C&& context) {
	basic_object_a cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				case 5:
					// key_b
					if((true && (*(uint32_t const*)(&cur.content[0]) | uint32_t(0x20202020) ) == uint32_t(0x7F79656B) && (cur.content[4] | 0x20 ) == 0x62)) {
						gen.discard_group();
					} else {
						err.unhandled_group_key(cur); gen.discard_group();
					}
					break;
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				case 5:
					// KEY_
					// running -  KEY_
					if((true && (*(uint32_t const*)(&cur.content[0]) | uint32_t(0x20202020) ) == uint32_t(0x7F79656B))) {
						switch(0x20 | int32_t(cur.content[4])) {
						case 0x61:
							// key_a
							if((true)) {
								cobj.key_a = parse_int(rh_token.content, rh_token.line, err);
							} else {
								cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
							}
							break;
						case 0x63:
							// key_c
							if((true)) {
								cobj.float_value = parse_float(rh_token.content, rh_token.line, err);
							} else {
								cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
							}
							break;
						default:
							cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
							break;
						}
					} else {
						cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
						}
					break;
				default:
					cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
					break;
				}
			}
		} else {
			cobj.int_value= parse_int(cur.content, cur.line, err);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
exercising_combinations parse_exercising_combinations(token_generator& gen, error_handler& err, C&& context) {
	exercising_combinations cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			err.unhandled_free_group(cur); gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				case 3:
					switch(0x20 | int32_t(cur.content[0])) {
					case 0x61:
						// aaa
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6161)) {
							cobj.aaa = parse_int(rh_token.content, rh_token.line, err);
						} else {
							err.unhandled_association_key(cur);
						}
						break;
					case 0x63:
						// ccc
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6363)) {
							free_int_fn(cobj, assoc_type, parse_int(rh_token.content, rh_token.line, err), err, cur.line, context);
						} else {
							err.unhandled_association_key(cur);
						}
						break;
					case 0x64:
						// ddd
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6464)) {
							
						} else {
							err.unhandled_association_key(cur);
						}
						break;
					default:
						err.unhandled_association_key(cur);
						break;
					}
					break;
				case 4:
					// bbbb
					if((true && (*(uint32_t const*)(&cur.content[0]) | uint32_t(0x20202020) ) == uint32_t(0x62626262))) {
						cobj.bbbb(assoc_type, parse_int(rh_token.content, rh_token.line, err), err, cur.line, context);
					} else {
						err.unhandled_association_key(cur);
					}
					break;
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
direct_group parse_direct_group(token_generator& gen, error_handler& err, C&& context) {
	direct_group cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			err.unhandled_free_group(cur); gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				case 3:
					switch(0x20 | int32_t(cur.content[0])) {
					case 0x61:
						// aaa
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6161)) {
							cobj.aaa = parse_exercising_combinations(gen, err, context);
						} else {
							cobj.any_group(cur.content, parse_exercising_combinations(gen, err, context), err, cur.line, context);
						}
						break;
					case 0x62:
						// bbb
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6262)) {
							cobj.bbb(parse_exercising_combinations(gen, err, context), err, cur.line, context);
						} else {
							cobj.any_group(cur.content, parse_exercising_combinations(gen, err, context), err, cur.line, context);
						}
						break;
					case 0x63:
						// ccc
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6363)) {
							free_ec_fn(cobj, parse_exercising_combinations(gen, err, context), err, cur.line, context);
						} else {
							cobj.any_group(cur.content, parse_exercising_combinations(gen, err, context), err, cur.line, context);
						}
						break;
					default:
						cobj.any_group(cur.content, parse_exercising_combinations(gen, err, context), err, cur.line, context);
						break;
					}
					break;
				default:
					cobj.any_group(cur.content, parse_exercising_combinations(gen, err, context), err, cur.line, context);
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
indirect_group parse_indirect_group(token_generator& gen, error_handler& err, C&& context) {
	indirect_group cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			err.unhandled_free_group(cur); gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				case 3:
					switch(0x20 | int32_t(cur.content[0])) {
					case 0x61:
						// aaa
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6161)) {
							cobj.aaa = ec_stub(gen, err, context);
						} else {
							cobj.any_group(cur.content, ec_sv_stub(cur.content, gen, err, context), err, cur.line, context);
						}
						break;
					case 0x62:
						// bbb
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6262)) {
							cobj.bbb(ec_stub(gen, err, context), err, cur.line, context);
						} else {
							cobj.any_group(cur.content, ec_sv_stub(cur.content, gen, err, context), err, cur.line, context);
						}
						break;
					case 0x63:
						// ccc
						if((true && (*(uint16_t const*)(&cur.content[1]) | 0x2020 ) == 0x6363)) {
							free_ec_fn(cobj, ec_stub(gen, err, context), err, cur.line, context);
						} else {
							cobj.any_group(cur.content, ec_sv_stub(cur.content, gen, err, context), err, cur.line, context);
						}
						break;
					default:
						cobj.any_group(cur.content, ec_sv_stub(cur.content, gen, err, context), err, cur.line, context);
						break;
					}
					break;
				default:
					cobj.any_group(cur.content, ec_sv_stub(cur.content, gen, err, context), err, cur.line, context);
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_value_mem_fn parse_free_value_mem_fn(token_generator& gen, error_handler& err, C&& context) {
	free_value_mem_fn cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			err.unhandled_free_group(cur); gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			cobj.free_value(parse_int(cur.content, cur.line, err), err, cur.line, context);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_value_fn parse_free_value_fn(token_generator& gen, error_handler& err, C&& context) {
	free_value_fn cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			err.unhandled_free_group(cur); gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			free_value(cobj, parse_int(cur.content, cur.line, err), err, cur.line, context);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_group_g_mem_fn parse_free_group_g_mem_fn(token_generator& gen, error_handler& err, C&& context) {
	free_group_g_mem_fn cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			cobj.free_group(parse_exercising_combinations(gen, err, context), err, cur.line, context);
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_group_g_fn parse_free_group_g_fn(token_generator& gen, error_handler& err, C&& context) {
	free_group_g_fn cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			free_group(cobj, parse_exercising_combinations(gen, err, context), err, cur.line, context);
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_group_g_mem parse_free_group_g_mem(token_generator& gen, error_handler& err, C&& context) {
	free_group_g_mem cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			cobj.free_group = parse_exercising_combinations(gen, err, context);
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_group_e_mem_fn parse_free_group_e_mem_fn(token_generator& gen, error_handler& err, C&& context) {
	free_group_e_mem_fn cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			cobj.free_group(ec_stub(gen, err, context), err, cur.line, context);
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_group_e_fn parse_free_group_e_fn(token_generator& gen, error_handler& err, C&& context) {
	free_group_e_fn cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			free_group(cobj, ec_stub(gen, err, context), err, cur.line, context);
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
free_group_e_mem parse_free_group_e_mem(token_generator& gen, error_handler& err, C&& context) {
	free_group_e_mem cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			cobj.free_group = ec_stub(gen, err, context);
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
basic_copy parse_basic_copy(token_generator& gen, error_handler& err, C&& context) {
	basic_copy cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				case 5:
					// key_b
					if((true && (*(uint32_t const*)(&cur.content[0]) | uint32_t(0x20202020) ) == uint32_t(0x7F79656B) && (cur.content[4] | 0x20 ) == 0x62)) {
						gen.discard_group();
					} else {
						err.unhandled_group_key(cur); gen.discard_group();
					}
					break;
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				case 5:
					// KEY_
					// running -  KEY_
					if((true && (*(uint32_t const*)(&cur.content[0]) | uint32_t(0x20202020) ) == uint32_t(0x7F79656B))) {
						switch(0x20 | int32_t(cur.content[4])) {
						case 0x61:
							// key_a
							if((true)) {
								cobj.key_a = parse_int(rh_token.content, rh_token.line, err);
							} else {
								cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
							}
							break;
						case 0x63:
							// key_c
							if((true)) {
								cobj.float_value = parse_float(rh_token.content, rh_token.line, err);
							} else {
								cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
							}
							break;
						default:
							cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
							break;
						}
					} else {
						cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
						}
					break;
				default:
					cobj.any_value(cur.content, assoc_type, parse_text(rh_token.content, rh_token.line, err), err, cur.line, context);
					break;
				}
			}
		} else {
			cobj.int_value= parse_int(cur.content, cur.line, err);
		}
	}
	cobj.finish(context);
	return cobj;
}
template<typename C>
optimize_names parse_optimize_names(token_generator& gen, error_handler& err, C&& context) {
	optimize_names cobj;
	for(token_and_type cur = gen.get(); cur.type != token_type::unknown && cur.type != token_type::close_brace; cur = gen.get()) {
		if(cur.type == token_type::open_brace) { 
			err.unhandled_free_group(cur); gen.discard_group();
			continue;
		}
		auto peek_result = gen.next();
		if(peek_result.type == token_type::special_identifier) {
			auto peek2_result = gen.next_next();
			if(peek2_result.type == token_type::open_brace) {
				gen.get(); gen.get();
				switch(int32_t(cur.content.length())) {
				default:
					err.unhandled_group_key(cur); gen.discard_group();
					break;
				}
			} else {
				auto const assoc_token = gen.get();
				auto const assoc_type = parse_association_type(assoc_token.content, assoc_token.line, err);
				auto const rh_token = gen.get();
				switch(int32_t(cur.content.length())) {
				case 6:
					// LG
					// running -  LG
					if((true && (*(uint16_t const*)(&cur.content[0]) | 0x2020 ) == 0x676C)) {
						switch(0x20 | int32_t(cur.content[2])) {
						case 0x30:
							// LG0BB
							// running -  BB
							if((true && (*(uint16_t const*)(&cur.content[3]) | 0x2020 ) == 0x6262)) {
								switch(0x20 | int32_t(cur.content[5])) {
								case 0x30:
									// lg0bb0
									if((true)) {
										cobj.lg0bb0 = parse_int(rh_token.content, rh_token.line, err);
									} else {
										err.unhandled_association_key(cur);
									}
									break;
								case 0x32:
									// lg0bb2
									if((true)) {
										cobj.lg0bb2 = parse_int(rh_token.content, rh_token.line, err);
									} else {
										err.unhandled_association_key(cur);
									}
									break;
								default:
									err.unhandled_association_key(cur);
									break;
								}
							} else {
								err.unhandled_association_key(cur);
								}
							break;
						case 0x31:
							// lg1bb1
							if((true && (*(uint16_t const*)(&cur.content[3]) | 0x2020 ) == 0x6262 && (cur.content[5] | 0x20 ) == 0x31)) {
								cobj.lg1bb1 = parse_int(rh_token.content, rh_token.line, err);
							} else {
								err.unhandled_association_key(cur);
							}
							break;
						default:
							err.unhandled_association_key(cur);
							break;
						}
					} else {
						err.unhandled_association_key(cur);
						}
					break;
				case 9:
					// NAMELONG
					// running -  NAMELONG
					if((true && (*(uint64_t const*)(&cur.content[0]) | uint64_t(0x2020202020202020) ) == uint64_t(0x676E6F6C656D616E))) {
						switch(0x20 | int32_t(cur.content[8])) {
						case 0x30:
							// namelong0
							if((true)) {
								cobj.namelong0 = parse_int(rh_token.content, rh_token.line, err);
							} else {
								err.unhandled_association_key(cur);
							}
							break;
						case 0x31:
							// namelong1
							if((true)) {
								cobj.namelong1 = parse_int(rh_token.content, rh_token.line, err);
							} else {
								err.unhandled_association_key(cur);
							}
							break;
						case 0x32:
							// namelong2
							if((true)) {
								cobj.namelong2 = parse_int(rh_token.content, rh_token.line, err);
							} else {
								err.unhandled_association_key(cur);
							}
							break;
						case 0x33:
							// namelong3
							if((true)) {
								cobj.namelong3 = parse_int(rh_token.content, rh_token.line, err);
							} else {
								err.unhandled_association_key(cur);
							}
							break;
						default:
							err.unhandled_association_key(cur);
							break;
						}
					} else {
						err.unhandled_association_key(cur);
						}
					break;
				default:
					err.unhandled_association_key(cur);
					break;
				}
			}
		} else {
			err.unhandled_free_value(cur);
		}
	}
	cobj.finish(context);
	return cobj;
}
}

