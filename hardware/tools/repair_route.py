"""Remove the autorouted tracks of the given nets and export a DSN for a repair pass.
Usage: /usr/bin/python3 repair_route.py <board_in> <ses_in> <dsn_out> NET [NET...]"""
import sys
import pcbnew

board = pcbnew.LoadBoard(sys.argv[1])
if sys.argv[2] != "-":
    assert pcbnew.ImportSpecctraSES(board, sys.argv[2])
nets = set(sys.argv[4:])
for t in list(board.GetTracks()):
    if t.GetNetname() in nets and not t.IsLocked():
        board.Remove(t)
pcbnew.SaveBoard(sys.argv[1] + ".repair.kicad_pcb", board)
pcbnew.ExportSpecctraDSN(board, sys.argv[3])
print("removed tracks for", nets)
