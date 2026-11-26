
/*-----------------------------------------------------------
 * This module supports an event-driven programming style
 * for simple games
 *----------------------------------------------------------*/


#define LIBPG_IMPL

#include 	<sys/times.h>
#include 	<map>
#include 	"../include/graphics.h"
#include 	<stdbool.h>
#include 	<signal.h>
#include 	"../include/audio.h"
#include 	"../include/list.h"
#include  	"../include/socket_events.h"

#ifndef STATUS_OK
#define STATUS_OK 201
#endif

using namespace std;

/*-------------------------------------
 * Globals
 *------------------------------------*/

#define TIMEBASE		20	// 10 ms
#define NTICKSREPEAT 	2	// 40 ms


unsigned int __USER_EVENTS;

// list of app close listeners


static map<uint, KeyEvent> pressedKeys;


// handlers defined for three event types 
static KeyEventHandler keyHandler;
static MouseEventHandler mouseHandler;
static TimerEventHandler timerHandler;
static Uint32 timerHandlerStamp;

// SDL allocated timer 
static SDL_TimerID my_timer_id = -1;


// for repeat keyboard events and timer event processing 
static int nTicks;
static int currTick, currTickRepeat;


static Uint8 mouse_buttons;

static Uint8 mouse_state;

static void convertKeyEvent(SDL_KeyboardEvent *ksdl, KeyEvent *ke) {
	ke->state = (ksdl->state == SDL_PRESSED) ? KEY_PRESSED : KEY_RELEASED;
	ke->keysym = SDL_GetKeyFromScancode(ksdl->keysym.scancode);
	ke->keyscan = ksdl->keysym.scancode;
	strncpy(ke->keyName,SDL_GetKeyName(ke->keysym),MAX_NAME-1); 
	ke->keyName[MAX_NAME-1]=0;

}


static void convertMouseMotionEvent(SDL_MouseMotionEvent *msdl, MouseEvent *me) {
	me->type = MOUSE_MOTION_EVENT;
	 
	
	me->x= msdl->x;
	me->y= msdl->y;
	
	if ( mouse_buttons == SDL_BUTTON_LEFT) me->button = BUTTON_LEFT;
	else if ( mouse_buttons ==SDL_BUTTON_RIGHT) me->button = BUTTON_RIGHT;
	else me->button =0;
	
	 
	me->state = mouse_state == SDL_PRESSED ? BUTTON_PRESSED : 0;
	
	me->dx= msdl->xrel;
	me->dy= msdl->yrel; 
	
	
}


#define MAX_CLICK_PERIOD	15

static MouseEvent lastMe;
static clock_t lastTicks;
static bool auto_repeat;
static int nTicksInRepeat = NTICKSREPEAT;


static void convertMouseButtonEvent(SDL_MouseButtonEvent *msdl, MouseEvent *me, bool*sendClick) {
	clock_t currTicks = times(NULL);
	
	me->type = MOUSE_BUTTON_EVENT;
	me->state = msdl->state == SDL_PRESSED ? BUTTON_PRESSED : BUTTON_RELEASED;
	
	if (me->state  == BUTTON_PRESSED) {
		mouse_buttons = msdl->button;
		mouse_state = msdl->state;
	}
	else {
		mouse_buttons = 0;
		mouse_state = 0;
	}
	 
	if ( msdl->button == SDL_BUTTON_LEFT) me->button = BUTTON_LEFT;
	else if ( msdl->button == SDL_BUTTON_RIGHT) me->button = BUTTON_RIGHT;
	else  me->button = 0; 
	
	// check send click
	*sendClick = lastMe.state == BUTTON_PRESSED && me->state == BUTTON_RELEASED &&
	    lastMe.button == me->button && currTicks - lastTicks < MAX_CLICK_PERIOD;
	 
	
	lastMe = *me;
	lastTicks = currTicks;
	
	me->x= msdl->x;
	me->y= msdl->y;
	
	me->dx= 0;
	me->dy= 0; 
}


// this callback is running on a separate thread
// generates a user event to process the base time in 
// the proper thread
static uint my_callbackfunc(Uint32 interval, void *param)
{
    SDL_Event event;
    
    /* In this example, our callback pushes an SDL_USEREVENT event
    into the queue, and causes our callback to be called again at the
    same interval: */

	SDL_memset(&event, 0, sizeof(event));
	 
    event.user.type = _TIMER_EVENT;
    event.user.timestamp = SDL_GetTicks();
    event.user.code = USER_BASETIME_EVENT;
    event.user.data1 = NULL;
    event.user.data2 = NULL;

    event.type = _TIMER_EVENT;
    
    SDL_PushEvent(&event);
    return(interval);
}

void graph_regist_key_handler(KeyEventHandler ke) {
	keyHandler = ke;
}


void graph_regist_mouse_handler(MouseEventHandler me) {
	mouseHandler = me;
}


void graph_regist_timer_handler(TimerEventHandler te, uint period) {
	if (te == NULL) {
		timerHandler = NULL;
		timebase_remove();
		return;
	}
	timerHandlerStamp = SDL_GetTicks();
	nTicks = (period-1) / TIMEBASE +1 ;  /* To round it down to the nearest TIMEBASE ms */
	currTick = 0;
	currTickRepeat = 0;
	 
	timerHandler = te;
	timebase_regist();
}

void graph_set_auto_repeat_off() {
	auto_repeat = false;
	currTickRepeat = 0;
    nTicksInRepeat = NTICKSREPEAT;
}

void graph_set_auto_repeat_on() {
	auto_repeat = true;
    currTickRepeat = 0;
    nTicksInRepeat = NTICKSREPEAT;
}

/*
 * auto repeat com configuração de velocidade
 * de 1 (mais lento) a 10 (mais rápido)
 */
void graph_set_auto_repeat_on_2(int velocity) {
    if (velocity < 1) velocity = 1;
    else if (velocity > 10) velocity = 10;
    
    nTicksInRepeat = (10 -velocity + 1);
	auto_repeat = true;
}

extern "C" {
void onTick();
bool onEnd();
}


void timebase_handler(Uint32 eventStamp) {
	if (nTicks != 0 && ++currTick == nTicks) {
		currTick = 0;
		onTick();
		if (timerHandler != NULL && timerHandlerStamp < eventStamp)
				timerHandler();
	}
	if (keyHandler!= NULL && auto_repeat && ++currTickRepeat == nTicksInRepeat   ) {
		currTickRepeat = 0;
		for (map<uint,KeyEvent>::iterator it = pressedKeys.begin(); 
			it != pressedKeys.end(); ++it) {
			keyHandler(it->second);
        }
	}
	// audio
	audio_process();
}

void timebase_regist() {
	if (nTicks == 0) nTicks = (1000-1) / TIMEBASE +1;
	// if (timerHandler != NULL || keyHandler != NULL)
	if (my_timer_id == -1) {
		my_timer_id = SDL_AddTimer(TIMEBASE, my_callbackfunc, NULL);
	}
}

void timebase_remove() {
	if (my_timer_id != -1) {
		SDL_RemoveTimer(my_timer_id);
		my_timer_id = -1;
	}
	
}


static void dispatch_response_cb(session_t session, msg_request_t *msg) {	 
	msg->on_response(msg->status, msg->resp, session == NULL ? NULL: session->context);
}

static void dispatch_msg_cb(session_t session, const char *msg) {
	session->on_msg(msg, session->context);
}


static void prepare_dispatch_response(msg_request_t *msg) {
	if (msg != NULL) {
		
		if (msg->session != NULL && msg->session->chn != NULL) {
				msg->session->chn->msg = NULL;
		}
		// adjust status 
#ifdef DEBUG
		printf("msg status = %d,msg='%s'\n", msg->status, msg->resp);
#endif
		if (msg->status == 0 || msg->status == STATUS_OK) { // no comm error
			if (msg->resp == NULL) {
				msg->session->state = Closed;
				pthread_mutex_destroy(&msg->session->lock);
				pthread_cond_destroy(&msg->session->empty);
			}
			else sscanf(msg->resp, "%d", &msg->status);
			
		
		
		}
		dispatch_response_cb(msg->session, msg);
		
			 
		if (msg->resp != NULL) free(msg->resp);
		
		if (msg->cmd != NULL) free(msg->cmd);
	
		free(msg);
	}
	
}

static void prepare_dispatch_notification(session_t session) {
	
	if (session != NULL && session->notification != NULL) {
		if (session->state == Closed) {
			printf("session notification after session closed!\n"); 
		}
		char* msg = get_notification(session);
#ifdef DEBUG
		printf("session notification = '%s'\n", msg);
#endif
		dispatch_msg_cb(session, msg);
		free(msg);
	}	 
}
		
static bool process_user_event(SDL_Event *event) {
    if (event->user.code == REQUEST_RESPONSE_EVENT) {
		msg_request_t *msg = (msg_request_t*) event->user.data1;
		
		prepare_dispatch_response(msg);
	}
	return true;
}

static bool process_timer_event(SDL_Event *event) {
	if (event->user.code == USER_BASETIME_EVENT) {
		timebase_handler(event->user.timestamp);
		
	}
	return true;
}


static bool process_notication_event(SDL_Event *event) {
#ifdef DEBUG
 printf("notification event, user_code=%d!\n", event->user.code);
#endif
	if (event->user.code == NOTIFICATION_EVENT) {
		session_t session = (session_t) event->user.data1;
		 
		prepare_dispatch_notification(session);
	}
	return true;
					
}

static void process_end_loop(SDL_Event *event) {
	if (event->user.code == END_SESSION_EVENT) {
		if (event->user.data1 != NULL)
			printf("END SESSION EVENT on %s!\n", (char*) event->user.data1);
		try {
			audio_close();
			if (event->user.data1 != NULL)
				printf("audio closed on %s!\n", (char*) event->user.data1);
			SDL_Quit();
			if (event->user.data1 != NULL)
				printf("SDL_Quit on %s!\n", (char*) event->user.data1);
		}
		catch(...) {
			if (event->user.data1 != NULL)
				printf("something went wrong on %s termination!\n", 
							(char*) event->user.data1);
		}
	}
}


/*-------------------------------------
 *  Properly refresh window
 *------------------------------------*/
void  graph_start() {
	SDL_Event event;
	KeyEvent keyEvent;
	MouseEvent mouseEvent;

	map<uint,KeyEvent>::iterator it;
	
	
	timebase_regist();

	
	while ( SDL_WaitEvent(&event)  && !__done) {
		if (event.type == _NOTIFICATION_EVENT) {
			if (!process_notication_event(&event)) return;
		}
		else if (event.type == _RESPONSE_EVENT) {
			if (!process_user_event(&event)) {
				printf("battleship terminated!\n" );
				return;
			}
		}
		else if (event.type == _TIMER_EVENT) {
			if (!process_timer_event(&event)) return;
		}
		else if (event.type == _END_LOOP) {
			process_end_loop(&event);
			return;
		}
		else {
			switch (event.type) {
				case SDL_KEYDOWN:	
					if (keyHandler != NULL) {
						convertKeyEvent((SDL_KeyboardEvent*) &event, &keyEvent);
						if ((it = pressedKeys.find(keyEvent.keyscan)) == pressedKeys.end()) {
							pressedKeys[keyEvent.keyscan] = keyEvent;
							keyHandler(keyEvent);
						}
					}
					break;
				case SDL_KEYUP:
					if (keyHandler != NULL) {
						convertKeyEvent((SDL_KeyboardEvent*) &event, &keyEvent);
						if ((it = pressedKeys.find(keyEvent.keyscan)) != pressedKeys.end()) {
							pressedKeys.erase(it);
							keyHandler(keyEvent);
						}
					}
					break;
				case SDL_MOUSEMOTION:
					if (mouseHandler != NULL) {
						convertMouseMotionEvent((SDL_MouseMotionEvent*) &event, &mouseEvent);
						mouseHandler(mouseEvent);
					}
					break;
				case SDL_MOUSEBUTTONDOWN:
				case SDL_MOUSEBUTTONUP: {
					bool sendClick;
					if (mouseHandler != NULL) {
						convertMouseButtonEvent((SDL_MouseButtonEvent*) &event, &mouseEvent, &sendClick);
						mouseHandler(mouseEvent);
						if (sendClick) {
							mouseEvent.state = BUTTON_CLICK;
							mouseHandler(mouseEvent);
						}
					}
					break;
				}
					
				case SDL_QUIT:
					if (onEnd()) {
						SDL_Quit();
						return;
					}
					break;
				default:
					break;
				
			}
		}
		
	    // refresh graphics
        graph_refresh();
	 
	}
	audio_close();
	SDL_Quit();
} 

 	 


