// The course's pieces made ready before they're drawn (docs/d3d9-backend.md,
// "Hitches while the course loads"). On the 360 a loaded piece was drawn from
// where it was loaded; here its textures and meshes are objects to make, fill
// and send to the GPU, 20-50 ms of one frame on a slow PC when the piece was
// drawn as soon as it had loaded. So while a race draws its course, a piece
// that loads is drawn once its meshes are made and its textures sent, spread
// over the frames in between, as if the disc had been that much slower.
//
// Behind --throttle_streaming ("Throttle Streaming" in itcconfig, off by
// default); off, everything is drawn as soon as it has loaded.
//
// Without the course merged into texture arrays only (Direct3D 9): merged
// textures are copied into their arrays by the draws' own walks.

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

namespace native::stream_ahead {

// Main thread, each Scenery::Update: whether the last one drew any piece
// (until then everything is shown at once), and at the course's unload.
void SetCourseShown(bool shown);
// Any thread: pieces wait, and the work is spread over frames.
bool Streaming();

// A piece's meshes still to be made.
using MeshCount = std::shared_ptr<std::atomic<int32_t>>;
// Loader thread, around a piece's parsing: what it loads is the piece's.
void BeginPiece();
void EndPiece(uint32_t object, uint32_t xpr_data);
// The piece being parsed on this thread's, null outside one.
MeshCount PieceMeshes();
// The piece is let go.
void PieceReset(uint32_t object);
// Main thread, once an update: whether a loaded piece can be drawn. A near
// one always; after kMostUpdates it's drawn without its textures sent.
bool PieceReady(uint32_t object, double distance);

// Main thread: whether a car part's new mesh can be made for the packet
// `packet` (draws::PacketSerial): a car that loads in a race brings about 50
// (2 MB), made over the next few packets, its parts drawn as they are. Always
// in a race's first seconds, when the player's own car is made.
bool TakeCarMesh(uint32_t packet);
// A car part's mesh of that many bytes made.
void CarMeshMade(size_t bytes);

// An XPR's textures (its data's address as the texture cache has it) to be
// sent, and sent, given up or released. Any thread.
void XprPending(uint32_t data);
void XprDone(uint32_t data);

}  // namespace native::stream_ahead
