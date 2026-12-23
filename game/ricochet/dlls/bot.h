//
// Bots to play against. See bot.cpp.
//

#ifndef BOT_H
#define BOT_H

void	Bot_Init( void );
void	Bot_ServerActivate( void );
void	Bot_Disconnected( edict_t *ent );
void	Bot_StartFrame( void );

#endif
