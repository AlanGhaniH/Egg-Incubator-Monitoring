// static/script.js

const tempChartCtx = document.getElementById('tempChart').getContext('2d');
const humChartCtx = document.getElementById('humChart').getContext('2d');
const thermostatChartCtx = document.getElementById('thermostatChart').getContext('2d');

const tempChart = new Chart(tempChartCtx, {
    type: 'line',
    data: {
        labels: [],
        datasets: [{
            label: 'Temp (°C)',
            data: [],
            borderColor: '#FF5733',
            backgroundColor: 'rgba(255, 87, 51, 0.2)',
            fill: true
        }]
    }
});

const humChart = new Chart(humChartCtx, {
    type: 'line',
    data: {
        labels: [],
        datasets: [{
            label: 'Humidity (%)',
            data: [],
            borderColor: '#007BFF',
            backgroundColor: 'rgba(0, 123, 255, 0.2)',
            fill: true
        }]
    }
});

const thermostatChart = new Chart(thermostatChartCtx, {
    type: 'line',
    data: {
        labels: [],
        datasets: [{
            label: 'Thermostat Temp (°C)',
            data: [],
            borderColor: '#28A745',
            backgroundColor: 'rgba(40, 167, 69, 0.2)',
            fill: true
        }]
    }
});

function fetchData() {
    fetch('/data')
        .then(response => response.json())
        .then(data => {
            tempChart.data.labels = data.timestamps;
            tempChart.data.datasets[0].data = data.temps;
            tempChart.update();

            humChart.data.labels = data.timestamps;
            humChart.data.datasets[0].data = data.hums;
            humChart.update();

            thermostatChart.data.labels = data.timestamps;
            thermostatChart.data.datasets[0].data = data.thermostatTemps;
            thermostatChart.update();
        });
}

setInterval(fetchData, 2000);
fetchData();
