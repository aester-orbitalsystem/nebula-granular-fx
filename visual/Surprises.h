#pragma once

namespace nebula::visual
{

// What some days of the year bring, from 0 to 1. The renderer eases them in and out.
struct Visitors
{
    float heart = 0.0f;   // a star is born deep in the gas and stays
    float ring = 0.0f;    // a ring of light opens slowly around the middle, again and again
    float comet = 0.0f;   // a comet crosses the picture in a minute and a half, again and again
    float leanX = 0.0f, leanY = 0.0f;   // -1 to 1: the light comes a little more from that side
};

// What starts the hidden moments of the picture. They never touch the sound. With all of it off, the picture is the usual one.
struct Surprises
{
    bool hold = false;   // the logo is held with the version panel open: the gas falls into the star, then bursts
    bool sky = false;    // the colours of 20 October
    bool calm = false;   // the system asks for less motion: no flash and no shaking
    // The mouse on the bare nebula. It counts only while the nebula sleeps.
    struct Hand
    {
        bool isOver = false, isDown = false;
        float x = 0.0f, y = 0.0f;   // from the middle of the view, up and right, in heights of the view
    } hand;
    float storm = 0.0f;  // winds that throw the gas about, 0 to 1
    Visitors visitors;
};

// What the window does during a supernova or just before one. Without one, everything but the visitors keeps these values.
struct Stage
{
    bool running = false;
    float heart = 0.0f;                  // how far the beats are, 0 to 1
    bool isFromHeart = false;            // they have ended in a blast
    bool exploded = false;               // from the dark before the blast on: too late to let go, and the version panel stays closed
    float controls = 1.0f, logo = 1.0f;  // how visible the controls are, and the logo, which goes last
    bool reachable = true;               // whether the controls answer to the mouse and the keyboard
    float shakeX = 0.0f, shakeY = 0.0f;  // how far the nebula is moved, in heights of its view
    float starTurn = 0.0f;               // the star of the logo in the header leaves its place for the ellipse: its angle, clockwise from the bottom,
    float starAway = 0.0f;               // and how far it is on its way there, 0 to 1
    Visitors seen;                       // how much of each visitor the picture shows now, the comet only while it is well inside
};

// The nebula's view in the window, in pixels, from the lower left corner.
struct View { float left = 0.0f, bottom = 0.0f, width = 0.0f, height = 0.0f; };

} // namespace nebula::visual
