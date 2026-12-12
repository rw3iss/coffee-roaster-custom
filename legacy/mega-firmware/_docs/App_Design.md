# Web + Serial:
-framework:
    -react + nest backend + mongo
    -minimal layout lib (ant or react)
    -toast notification system

-website UI running:
    -local DB adapter set to storage mechanism: local mongo DB for now, could be JSON file/remote DB, file dir...
    -config set to websocket/repl of arduino
    -UI commands send to backend

-backend server:
    -local app electron instance?
    -receives US commands
    -receives commands and delegates to App to perform functions
    -load and save config + profiles/data to mongodb

-main UI:
    -start: if config/communication off, prompt config + msg.
    -link: profile,

-Profile/Play mode:
    -pause, play, record, load profile...
    -loading saved to SD card: initial meta + time record at bottom.



# MVP Format:
-screens



# ComponentBase:
-bubbles events up to parent to "redraw", ie. some child state changed.


// basically a view + event manager
# UI:
components;
renderer;
screen;

addComponent();
removeComponent();

drawComponents(screen);

onEvent(event):
    -handles ie. component state changes, and tells screen to redraw.
    -handles ie. control event such as "button pressed"

# ComponentRenderer:
draw(screen, components);
    -lays out the components on the screen, scaled according to its size and the components sizes
    -



# HomeView : View
-children: [ RowSelect ] ?

# RowSelect:
-children: [ ColumnSelect, ColumnSelect, ColumnSelect ];
-selectNext:
    -selet

# Need:


ViewStack or ViewManager:
-app starts, initializes, then:
    -sets up/initializes HomeView
        -HomeView has controls that, when clicked, fire events. Some may bubble up... and ViewManager can handle them to change the current page or do something.
            -some views should be able to fire "Control Events" to control the hardware (ie. set heater to temperature, turn fan on, etc)...
            -so if a button is clicked or a value is increased... this event gets picked up first by that view, which can handle/calculate the state change...
            -then this event will also probably raise other AppEvents? s
                -otherwise it would be handling passed-in callback props (ie. onIncreaseTemperature, etc)
                -better design is? View says "Set temperature to"


ControlInterface receives control event... passes to UI