const urlInput = document.getElementById('urlInput');
const resultDiv = document.getElementById('result');
const platformBadge = document.getElementById('platformBadge');
const titleDisplay = document.getElementById('titleDisplay');
const nextButton = document.getElementById('nextButton');
const loadingDiv = document.getElementById('loading');
const pasteHint = document.querySelector('.paste-hint');

let detectedData = null;

// Auto-hide paste hint
urlInput.addEventListener('input', () => {
    pasteHint.style.display = urlInput.value ? 'none' : 'block';
});

// Auto-detect on paste
urlInput.addEventListener('paste', (e) => {
    setTimeout(() => {
        checkURL(urlInput.value);
    }, 100);
});

// Auto-detect saat typing (setelah panjang cukup)
urlInput.addEventListener('input', () => {
    const url = urlInput.value.trim();
    if (url.length > 15) {
        clearTimeout(window.typingTimer);
        window.typingTimer = setTimeout(() => checkURL(url), 500);
    }
});

async function checkURL(url) {
    if (!url.startsWith('http')) return;
    
    loadingDiv.style.display = 'block';
    resultDiv.style.display = 'none';
    
    try {
        const response = await fetch('http://localhost:8080/api/detect', {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json',
            },
            body: JSON.stringify({ url: url })
        });
        
        const data = await response.json();
        
        if (data.status === 'ok') {
            detectedData = data;
            displayResult(data);
        } else {
            showError('URL tidak valid atau tidak didukung');
        }
    } catch (error) {
        showError('Gagal terhubung ke server');
    } finally {
        loadingDiv.style.display = 'none';
    }
}

function displayResult(data) {
    platformBadge.textContent = data.platform.toUpperCase();
    titleDisplay.textContent = data.title;
    
    resultDiv.className = '';
    resultDiv.classList.add(data.platform);
    resultDiv.style.display = 'block';
    nextButton.style.display = 'block';
    
    // Simpan ke localStorage untuk halaman berikutnya
    localStorage.setItem('downloadData', JSON.stringify(data));
}

function showError(message) {
    platformBadge.textContent = 'ERROR';
    titleDisplay.textContent = message;
    resultDiv.className = 'error';
    resultDiv.style.display = 'block';
    nextButton.style.display = 'none';
}

// Next button handler
nextButton.addEventListener('click', () => {
    if (detectedData) {
        // Redirect ke halaman download sesuai platform
        window.location.href = `/${detectedData.platform}.html`;
    }
});