#pragma bank 255

#include <string.h>
#include <stdlib.h>
#include <gbdk/platform.h>
#include "system.h"
#include "vm.h"
#include "gbs_types.h"
#include "events.h"
#include "input.h"
#include "math.h"
#include "actor.h"
#include "scroll.h"
#include "game_time.h"
#include "actor_behavior.h"
#include "states/platform.h"
#include "collision.h"
#include "data_manager.h"
#include "data/game_globals.h"

UBYTE actor_behavior_ids[MAX_ACTORS];
UBYTE actor_states[MAX_ACTORS];
WORD actor_vel_x[MAX_ACTORS];
WORD actor_vel_y[MAX_ACTORS];
UBYTE actor_counter_a[MAX_ACTORS];
UBYTE actor_counter_b[MAX_ACTORS];
UBYTE actor_linked_actor_idx[MAX_ACTORS];

WORD trail_buffer_x[TRAIL_LENGTH]; 
WORD trail_buffer_y[TRAIL_LENGTH]; 

UBYTE current_behavior;
WORD new_actor_x;
WORD new_actor_y;
WORD col_tx;
WORD col_ty;
WORD current_actor_x;

const UBYTE snake_part_delays[] = { 5, 5, 5, 4, 4, 3, 3, 2 };

void actor_behavior_init(void) BANKED {
    memset(actor_behavior_ids, 0, sizeof(actor_behavior_ids));
	memset(actor_states, 0, sizeof(actor_states));
	memset(actor_vel_x, 0, sizeof(actor_vel_x));
	memset(actor_vel_y, 0, sizeof(actor_vel_y));
	memset(actor_counter_a, 0, sizeof(actor_counter_a));
	memset(actor_counter_b, 0, sizeof(actor_counter_b));
	memset(actor_linked_actor_idx, 0, sizeof(actor_linked_actor_idx));
	memset(trail_buffer_x, 0, sizeof(trail_buffer_x));
	memset(trail_buffer_y, 0, sizeof(trail_buffer_y));
}

UWORD check_collision(UWORD start_x, UWORD start_y, bounding_box_t *bounds, col_check_dir_e check_dir) BANKED{    
    switch (check_dir) {
        case CHECK_DIR_LEFT:  // Check left (bottom left)
            col_tx = (((start_x >> 4) + bounds->left) >> 3);
            col_ty = (((start_y >> 4) + bounds->bottom) >> 3);
            if (tile_at(col_tx, col_ty) & COLLISION_RIGHT) {
                return ((col_tx + 1) << 7) - (bounds->left << 4);
            }
            return start_x;
        case CHECK_DIR_RIGHT:  // Check right (bottom right)
            col_tx = (((start_x >> 4) + bounds->right) >> 3);
            col_ty = (((start_y >> 4) + bounds->bottom) >> 3);
            if (tile_at(col_tx, col_ty) & COLLISION_LEFT) {
                return (col_tx << 7) - ((bounds->right + 1) << 4);
            }
            return start_x;
        case CHECK_DIR_UP:  // Check up (middle up)
            col_ty = (((start_y >> 4) + bounds->top) >> 3);
            col_tx = (((start_x >> 4) + ((bounds->left + bounds->right) >> 1)) >> 3);
            if (tile_at(col_tx, col_ty) & COLLISION_BOTTOM) {
                return ((col_ty + 1) << 7) - ((bounds->top) << 4);
            }
            return start_y;
        case CHECK_DIR_DOWN:  // Check down (right bottom and left bottom)
            col_ty = (((start_y >> 4) + bounds->bottom) >> 3);
            col_tx = (((start_x >> 4) + bounds->left) >> 3);
            if (tile_at(col_tx, col_ty) & COLLISION_TOP) {
                return ((col_ty) << 7) - ((bounds->bottom + 1) << 4);
            }			
			col_tx = (((start_x >> 4) + bounds->right) >> 3);
			if (tile_at(col_tx, col_ty) & COLLISION_TOP) {
                return ((col_ty) << 7) - ((bounds->bottom + 1) << 4);
            }
            return start_y;
    }
    return start_x;
}

void actor_behavior_update(void) BANKED {
	for (UBYTE i = 0; i < MAX_ACTORS; i++){
		actor_t * actor = (actors + i);
		if (!actor->active){
			continue;
		}
		current_behavior = actor_behavior_ids[i];
		switch(current_behavior){	
			case 0:
			break;	
			case 1://Bouncing Snake
			switch(actor_states[i]){
				case 0: //Init
					if ((((actor->pos.x >> 4) + 8) - draw_scroll_x) < BEHAVIOR_ACTIVATION_THRESHOLD){ actor_states[i] = 1; }
					break;
				case 1: //Main state
					current_actor_x = ((actor->pos.x >> 4) + 8) - draw_scroll_x;
					if (current_actor_x > BEHAVIOR_DEACTIVATION_THRESHOLD || current_actor_x < BEHAVIOR_DEACTIVATION_LOWER_THRESHOLD){ 
						actor_states[i] = 255; 
						break;
					}
					actor_vel_y[i] += (plat_grav >> 9);
					actor_vel_y[i] = MIN(actor_vel_y[i], (plat_max_fall_vel >> 9));
					//Apply velocity
					WORD new_y =  actor->pos.y + actor_vel_y[i];
					WORD new_x =  actor->pos.x + actor_vel_x[i];
					//Tile Collision
					actor->pos.x = check_collision(new_x, actor->pos.y, &actor->bounds, ((actor->pos.x > new_x) ? CHECK_DIR_LEFT : CHECK_DIR_RIGHT));
					if (actor->pos.x != new_x){
						actor_vel_x[i] = -actor_vel_x[i];
					}
					actor->pos.y = check_collision(actor->pos.x, new_y, &actor->bounds, ((actor->pos.y > new_y) ? CHECK_DIR_UP : CHECK_DIR_DOWN));
					if (actor->pos.y < new_y){
						actor_vel_y[i] = -60;
					} else if (actor->pos.y > new_y){
						actor_vel_y[i] = 0;
					}
					//Animation
					if (actor_vel_x[i] < 0) {
						actor_set_dir(actor, DIR_LEFT, TRUE);
					} else if (actor_vel_x[i] > 0) {
						actor_set_dir(actor, DIR_RIGHT, TRUE);
					} else {
						actor_set_anim_idle(actor);
					}
					
					if (game_time & 15){
						// Update the Trail Buffer
						// TRAIL_LENGTH is a power of 2 so we can bitmask instead of modulo
						actor_counter_a[i]++;
						UBYTE trail_head = actor_counter_a[i] & TRAIL_MASK;
						trail_buffer_x[trail_head] = actor->pos.x;
						trail_buffer_y[trail_head] = actor->pos.y;
						
						UBYTE trail_actor_idx = actor_linked_actor_idx[i];
						UBYTE delay_idx = 0;
						UBYTE delay = snake_part_delays[0];//FOLLOWER_DELAY;//
						while (trail_actor_idx != 0){
							actor_t * trail_actor = (actors + trail_actor_idx);
												
							// TRAIL_LENGTH is a power of 2 so we can bitmask instead of modulo
							UBYTE trail_buffer_index = (trail_head - delay) & TRAIL_MASK;
						
							// Hard snap to delayed position
							trail_actor->pos.x = trail_buffer_x[trail_buffer_index];
							trail_actor->pos.y = trail_buffer_y[trail_buffer_index];
														
							delay_idx++;
							delay += snake_part_delays[delay_idx];//FOLLOWER_DELAY;//
							trail_actor_idx = actor_linked_actor_idx[trail_actor_idx];
						}									
					}
					break;
				case 255: //Deactivate
					deactivate_actor(actor);
					break;
			}		
			break;		
		}	
	}
}

void vm_set_actor_behavior(SCRIPT_CTX * THIS) OLDCALL BANKED {
    UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
    UBYTE behavior_id = *(uint8_t *)VM_REF_TO_PTR(FN_ARG1);
    actor_behavior_ids[actor_idx] = behavior_id;
}

void vm_get_actor_behavior(SCRIPT_CTX * THIS) OLDCALL BANKED {
    UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
	script_memory[*(int16_t*)VM_REF_TO_PTR(FN_ARG1)] = actor_behavior_ids[actor_idx];
}

void vm_set_actor_state(SCRIPT_CTX * THIS) OLDCALL BANKED {
    UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
    UBYTE state_id = *(uint8_t *)VM_REF_TO_PTR(FN_ARG1);
    actor_states[actor_idx] = state_id;
}

void vm_get_actor_state(SCRIPT_CTX * THIS) OLDCALL BANKED {
    UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
	script_memory[*(int16_t*)VM_REF_TO_PTR(FN_ARG1)] = actor_states[actor_idx];
}

void vm_set_actor_velocity_x(SCRIPT_CTX * THIS) OLDCALL BANKED {
    UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
    WORD vel_x = *(int16_t *)VM_REF_TO_PTR(FN_ARG1);
    actor_vel_x[actor_idx] = vel_x;
}

void vm_set_actor_velocity_y(SCRIPT_CTX * THIS) OLDCALL BANKED {
    UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
    WORD vel_y = *(int16_t *)VM_REF_TO_PTR(FN_ARG1);
    actor_vel_y[actor_idx] = vel_y;
}

void vm_set_actor_linked_actor_idx(SCRIPT_CTX * THIS) OLDCALL BANKED {
	UBYTE actor_idx = *(uint8_t *)VM_REF_TO_PTR(FN_ARG0);
    UBYTE linked_actor_idx = *(int16_t *)VM_REF_TO_PTR(FN_ARG1);
    actor_linked_actor_idx[actor_idx] = linked_actor_idx;
}