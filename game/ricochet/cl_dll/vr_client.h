//
// What the client needs to know about the headset. The engine tracks the head and
// hands and passes them on in vr_ cvars; this turns them into world positions,
// draws the discs in the hands, and works out where a throw will go.
//

#ifndef VR_CLIENT_H
#define VR_CLIENT_H

enum { VR_HAND_THROW = 0, VR_HAND_OFF = 1 };

void	VR_ClientInit( void );
void	VR_ClientVidInit( void );

// True in an engine that draws for a headset.
bool	VR_Active( void );

// A hand in the world, with view angles (pitch is positive downwards).
void	VR_HandPose( int hand, float *origin, float *angles );

// Turns the command so that the disc goes where the hand points, without changing
// which way the player walks.
void	VR_AimCommand( struct usercmd_s *cmd );

void	VR_AddHandEntities( void );
void	VR_DrawAim( void );

// Fills the entity's matrix if it's one of the things held in a hand.
bool	VR_HandTransform( const struct cl_entity_s *ent, float (*matrix)[4] );

// A buzz in the throwing hand, 0 to 1.
void	VR_Buzz( float amount );

// Tells the engine about spectating, once a frame.
void	VR_ClientFrame( void );

#endif
