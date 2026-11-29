// Keeps time for the page. Timers in a worker keep running when the tab is
// in the background, where the page's own timers are slowed to once a second.
setInterval(() => postMessage(0), 5);
