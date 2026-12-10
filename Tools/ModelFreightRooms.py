"""Pressure inserts in metres. X=0 is the outer sill, X=2.45 the inner sill.

The Y axis flips during UE import. The glazing, leaf motion and lighting live
in the game so that glass can transmit the actual landscape in both directions.
"""
import math


def panel(k, x, y, z, size, finish, radius=.012):
    k.box((x, y, z), size, finish, radius)


def hatch(k, x, half_width, height):
    # A slot on each side of the opening receives a fully retracted leaf.
    for side in (-1, 1):
        width = half_width-.74
        for face in (-1, 1):
            panel(k, x+face*.117, side*(.74+width/2), height/2,
                  (.086, width, height), "Bone")
            panel(k, x+face*.168, side*.827, 1.08, (.09, .177, 2.16), "Frame")
            panel(k, x+face*.225, side*.827, .47, (.03, .136, .48), "Clay")
            panel(k, x+face*.196, side*1.09, 1.28, (.088, .239, .43), "Shell")
            panel(k, x+face*.242, side*1.09, 1.34, (.013, .183, .16), "Glass", .003)
            panel(k, x+face*.246, side*1.09, 1.20, (.023, .14, .034), "Lamp", .004)
        panel(k, x, side*1.524, height/2, (.18, .055, height), "Frame")
    panel(k, x, 0, (height+2.17)/2, (.30, 3.10, height-2.17), "Shell")
    panel(k, x, 0, 2.175, (.39, 1.85, .055), "Stripe")
    panel(k, x, 0, -.012, (.54, 1.69, .037), "Tread", .006)
    if height > 2.50:
        # Recessed status rail, with short emergency handles flanking each hatch.
        for face in (-1,1):
            panel(k, x+face*.158, 0, 2.34, (.064, 1.43, .26), "Frame")
            for side in (-1,1):
                y=side*1.36
                panel(k,x+face*.205,y,1.09,(.081,.082,.79),"Pipe")
                for z in (.70,1.48):
                    panel(k,x+face*.192,y,z,(.103,.118,.097),"Frame")
                panel(k,x+face*.202,side*.627,2.34,(.033,.058,.154),"Amber")
    if height>3.:
        for face in (-1,1):
            panel(k,x+face*.181,0,2.91,(.164,2.87,.66),"Frame",.037)
            for j in range(3):
                panel(k,x+face*.274,0,2.76+j*.154,(.053,2.51,.093),"Handling")


def door(k):
    # A single reusable moving half-door, shown from either direction.
    panel(k, 0, 0, 1.083, (.087, .75, 2.166), "Frame", .024)
    for face in (-1, 1):
        panel(k, face*.046, 0, 1.18, (.023, .685, 1.85), "Handling", .01)
        panel(k, face*.058, 0, 1.59, (.014, .604, .785), "Shell", .005)
        panel(k, face*.063, 0, 1.71, (.011, .52, .39), "Handling", .004)
        panel(k, face*.068, 0, 1.40, (.012, .50, .126), "Grille", .004)
        for y in (-.21,.21):
            panel(k, face*.072, y, 1.71, (.017,.019,.29), "Pipe", .003)
        panel(k, face*.071, 0, 1.73, (.016,.123,.053), "Lamp", .003)
        panel(k, face*.071, 0, 1.62, (.016,.282,.021), "Stripe", .003)
        panel(k, face*.061, 0, .91, (.019, .587, .365), "Clay", .006)
        panel(k, face*.066, 0, .19, (.013, .62, .174), "Grille", .005)
        panel(k, face*.069, 0, 1.146, (.011, .67, .047), "Stripe", .003)
        for i in range(3):
            panel(k, face*.069, 0, .49+.08*i, (.016, .46, .028), "Pipe", .004)


def window_band(k, x, y, bottom, top, span, thick, front=False):
    """Box-section reveals with exterior flashing and an interior sill."""
    def member(u, z, width, height, finish, extra=0.):
        pos = (x, y+u, z) if front else (x+u, y, z)
        size = (thick+extra, width, height) if front else (width, thick+extra, height)
        k.box(pos, size, finish, .012)
    for side in (-1, 1):
        member(side*span/2, (top+bottom)/2, .095, top-bottom+.12, "Frame", .04)
    member(0, bottom, span+.15, .094, "Pipe", .10)
    member(0, bottom-.075, span+.14, .055, "Clay", .075)
    member(0, top, span+.15, .12, "Frame", .05)
    member(0, top-.097, span-.04, .064, "Bone")


def side_wall(k, sign, half_width, depth, height, windows, lower, upper, thickness):
    y = sign*(half_width+.045)
    x0 = -.08
    def section(start, end, bottom, top, finish):
        if end > start and top > bottom:
            panel(k, (start+end)/2, y, (bottom+top)/2, (end-start, .125, top-bottom), finish)
    for cx, span in windows:
        a, b = cx-span/2, cx+span/2
        section(x0, a, 0, height, "Bone")
        section(a, b, 0, lower, "Shell")
        section(a, b, upper, height, "Bone")
        window_band(k, cx, sign*(half_width+thickness/2-.05), lower, upper, span, thickness)
        x0 = b
    section(x0, depth, 0, height, "Bone")
    for z, mat, h in ((.155, "Frame", .31), (.36, "Clay", .08), (height-.115, "Shell", .23)):
        panel(k, depth/2, sign*(half_width-.03), z, (depth, .086, h), mat)
    for i in range(1, int(depth/1.85)+1):
        x = i*depth/(int(depth/1.85)+1)
        if all(abs(cx-x) > span/2+.10 for cx,span in windows):
            panel(k, x, sign*(half_width-.045), height/2, (.092, .093, height), "Pipe")


def workstation(k, depth, half_width, compact):
    # Folded bench, toe clearance, articulated displays and two instrument trays.
    x = depth-.57
    z = 1.983 if compact else 2.14
    board = 2.37 if compact else 4.04
    panel(k, depth-.116, 0, z, (.068, board, .307 if compact else .423), "Frame", .018)
    for s in (-1,1):
        panel(k, depth-.161, s*(board/2-.105), z, (.026, .047, .19), "Stripe", .004)
        panel(k, depth-.128, s*(board/2-.07), 1.13, (.079,.13,1.29), "Pipe")
    width = min(half_width*1.50, 3.47)
    panel(k, x, 0, .77, (.88, width, .095), "Pipe", .027)
    panel(k, x-.45, 0, .76, (.027, width-.03, .065), "Stripe")
    for sign in (-1, 1):
        y = sign*(width/2-.30)
        panel(k, x, y, .39, (.71, .50, .73), "Shell")
        for j in range(3):
            panel(k, x-.37, y, .18+.204*j, (.05, .47, .165), "Handling")
            panel(k, x-.399, y, .21+.204*j, (.016, .24, .035), "Pipe")
    count = 1 if compact else 2
    for i in range(count):
        y = (i-(count-1)*.5)*1.31
        panel(k, x+.21, y, 1.14, (.10, .15, .63), "Pipe")
        panel(k, x+.097, y, 1.39, (.16, 1.17, .72), "Frame", .04)
        panel(k, x+.003, y, 1.39, (.031, 1.075, .64), "Glass")
        for row in range(5):
            length = .17+.147*((row+2*i)%4)
            panel(k, x-.017, y+.46-length/2, 1.56-.083*row, (.013, length, .022),
                  "Lamp" if row < 2 else "Pipe", .002)
        for col in range(4):
            h = .1+.09*((i+col*3)%4)
            panel(k, x-.017, y-.245-col*.061, 1.155+h/2, (.013, .041, h), "Stripe", .002)
        panel(k, x-.25, y, .837, (.21, .68, .042), "Grille")
    if compact:
        return
    # Lockers, an upholstered bench, cable trays and a rack of sleeved cores.
    for j in range(3):
        xc = 3.32+j*.55 if half_width < 3 else depth-2.16-j*.55
        panel(k, xc, half_width-.30, 1.05, (.53, .55, 2.10), "Shell")
        panel(k, xc, half_width-.59, 1.11, (.485, .064, 1.89), "Handling")
        panel(k, xc, half_width-.63, 1.73, (.37, .025, .32), "Grille")
        panel(k, xc+.136, half_width-.65, 1.09, (.04, .045, .22), "Pipe")
        panel(k, xc, half_width-.63, 1.48, (.21, .023, .061), "Stripe")
    panel(k, 5.42, -half_width+.30, .22, (2.9, .56, .42), "Frame")
    for i in range(3):
        panel(k, 4.47+i*.94, -half_width+.36, .48, (.91, .63, .13), "Clay", .052)
    for i in range(5):
        k.cylinder(x, -1.58+i*.124, [(.83,.055),(.86,.055),(1.10+.03*(i%3),.052)], "Tread", 10)


def room(k, depth, half_width, height, windows, bottom, top, reveal, hall=False):
    # The pressure shell has a continuous collision floor beneath the decorative tiles.
    panel(k, (depth-.24)/2, 0, -.085, (depth+.24, 2*half_width+.24, .17), "Tread")
    panel(k, depth/2, 0, height+.085, (depth+.31, 2*half_width+.24, .17), "Liner")
    panel(k, depth, 0, height/2, (.18, 2*half_width+.24, height), "Handling")
    for i in range(math.ceil(depth)):
        step = depth/math.ceil(depth)
        panel(k, (i+.5)*step, 0, -.001, (step-.028, 1.413, .024), "Deck", .007)
    for side in (-1, 1):
        side_wall(k, side, half_width, depth, height, windows, bottom, top, reveal)
        panel(k, depth/2, side*.746, .006, (depth, .049, .012), "Stripe", .004)
        if half_width > 1.7:
            panel(k, 1.245, side*1.49, height/2, (2.47, .139, height), "Handling")
            panel(k, 1.235, side*1.397, 1.19, (1.83, .063, .92), "Grille")
            panel(k, 1.25, side*1.387, 1.72, (1.98, .076, .054), "Stripe")
            for x in (.52, 1.93):
                panel(k, x, side*1.337, .97, (.067, .092, 1.69), "Pipe")
            for x in (.77,1.23,1.69):
                panel(k,x,side*1.376,.466,(.404,.128,.32),"Frame",.019)
                panel(k,x,side*1.302,.466,(.335,.047,.24),"Shell")
                panel(k,x,side*1.273,.546,(.186,.027,.026),"Pipe",.004)
            panel(k,1.227,side*1.388,2.011,(1.72,.089,.42),"Frame",.021)
            k.stencil(1.227,side*1.34,2.011,1.49,.349,"Airlock",inward=True)
            panel(k,1.227,side*1.327,1.799,(1.69,.048,.035),"Lamp",.004)
        # Raised cable trunk and recessed light panels stay above the pedestrian sweep.
        for j in range(math.ceil(depth/2.)):
            step = depth/math.ceil(depth/2.)
            x = step*(j+.5)
            y = side*.94
            panel(k, x, y, height-.038, (step-.045, .38, .098), "Frame")
            panel(k, x, y, height-.095, (step*.75, .127, .031), "Lamp", .008)
            if height > 2.5:
                k.beam((x-.47,side*(half_width-.08),height-.54),
                       (x-.47,side*(half_width-.50),height-.085),.129,.162,"Pipe")
    for x in (0., 2.45):
        hatch(k, x, 1.55, height)
    if hall:
        # The common front module fits between the warehouse shutters and in both gate wings.
        for side in (-1,1):
            y = side*2.31
            panel(k, 0, y, .50, (.34, 1.57, 1.), "Handling")
            panel(k, 0, y, (height+2.58)/2, (.33, 1.57, height-2.58), "Bone")
            for edge in (1.61, 3.01):
                panel(k, 0, side*edge, height/2, (.36, .18, height), "Frame")
            window_band(k, 0., y, 1., 2.58, 1.27, .44, True)
            panel(k, .055, side*3.23, 1.58, (.49, .48, 5.61), "Shell")
            panel(k, -.22, side*3.23, 1.90, (.095, .19, 2.88), "Clay")
            panel(k, -.27, side*3.23, 2.68, (.047, .134, .86), "Lamp")
            for i in range(4):
                panel(k, 4.09+1.29*i, side*(half_width-.36), .42, (1.21,.68,.84), "Handling")
                panel(k, 4.09+1.29*i, side*(half_width-.36), .89, (1.24,.73,.104), "Pipe")
                panel(k, 4.09+1.29*i, side*(half_width-.724), .53, (1.09,.042,.27), "Shell")
                panel(k, 4.09+1.29*i, side*(half_width-.755), .65, (.33,.027,.04), "Stripe")
            for i in range(3):
                x = 4.26+i*1.51
                panel(k, x, side*(half_width-.12), 1.98, (1.32,.20,1.21), "Frame")
                panel(k, x, side*(half_width-.235), 1.96, (1.17,.043,.94), "Grille" if i==1 else "Handling")
                panel(k, x, side*(half_width-.272), 2.55, (.95,.071,.037), "Lamp")
                for row in range(3):
                    panel(k, x-.41, side*(half_width-.266), 1.84+.13*row, (.16,.027,.045), "Stripe")
        panel(k, .05, 0, 4.12, (.52, 6.93, 1.36), "Shell")
        panel(k, -.48, 0, 3.45, (1.31, 6.96, .19), "Clay")
        panel(k, -.96, 0, 3.34, (.13, 5.94, .05), "Lamp")
        panel(k, -.055, 0, -.50, (.41, 6.76, .991), "Shell")
    elif half_width > 1.7:
        for side in (-1,1):
            panel(k, 0, side*2.1, height/2, (.215, 1.24, height), "Shell")
    workstation(k, depth, half_width, half_width < 1.7)
    for side in (-1,1):
        panel(k, depth-.15, side*(half_width-.18), height/2, (.21,.23,height), "Frame")
        panel(k, depth-.26, side*(half_width-.18), height*.67, (.043,.096,height*.47), "Lamp")


def field_room(k):
    room(k, 10.31, 2.62, 2.67, [(5.75, 1.26), (7.89, 1.26)], 1.085, 2.235, .78)


def pod_room(k):
    room(k, 6.47, 1.475, 2.255, [(4.285, 1.50)], .865, 2.005, .53)


def control_room(k):
    room(k, 11.75, 3.025, 3.47, [], 0., 0., 0., True)


BUILDERS = {"Workroom":field_room, "PodRoom":pod_room, "ControlRoom":control_room, "PressureLeaf":door}
