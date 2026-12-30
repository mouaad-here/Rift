// Orbital atlas  /  motion study
const orbit = {
  name: "Europa",
  radius: 164,
  period: 3.55,
  color: "#ffbe76"
}

function position(day) {
  const angle = day * Math.PI * 2 / orbit.period
  return {
    x: Math.cos(angle) * orbit.radius,
    y: Math.sin(angle) * orbit.radius
  }
}

const moon = position(21)
console.log(orbit.name, moon)
