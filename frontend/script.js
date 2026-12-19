
const API_BASE = "https://inode-simulator.onrender.com/api";
const MAX_INODES = 20;
const MAX_BLOCKS = 200;

let files = [];
let blocks = [];
let selectedInode = null;
let previousUsedBlocks = new Set();

/* ---------- MESSAGE DISPLAY ---------- */

function showMessage(message) {
    const element = document.getElementById("message");

    if (element) {
        element.textContent = message;
    }
}

function setText(id, value) {
    const element = document.getElementById(id);
    if (element) element.textContent = value;
}

/* ---------- COMMUNICATION WITH C SERVER ---------- */

async function postRequest(endpoint, parameters = {}) {
    const response = await fetch(API_BASE + endpoint, {
        method: "POST",
        headers: {
            "Content-Type": "application/x-www-form-urlencoded;charset=UTF-8"
        },
        body: new URLSearchParams(parameters)
    });

    if (!response.ok) {
        throw new Error("Server returned HTTP " + response.status);
    }

    const result = await response.json();

    if (!result.ok) {
        throw new Error(result.message || "Operation failed");
    }

    return result;
}


async function refreshDashboard() {
    try {
        const response = await fetch(API_BASE + "/state");

        if (!response.ok) {
            throw new Error("HTTP " + response.status);
        }

        const data = await response.json();

        if (!data.ok) {
            throw new Error("Unable to retrieve file-system state");
        }

        files = data.inodes.map(inode => ({
            inode: inode.inode,
            name: inode.filename,
            size: inode.size,
            isOpen: inode.open,
            permissions: inode.permissions,
            direct: inode.direct,
            single: inode.single,
            double: inode.double,
            triple: inode.triple,
            mapping: inode.mapping || []
        }));

        blocks = Array.from(
            { length: MAX_BLOCKS },
            (_, id) => ({
                id,
                used: false,
                pointer: false,
                newlyAllocated: false
            })
        );

        const currentUsedBlocks = new Set();

        data.blocks.forEach(block => {
            blocks[block.id].used = true;
            blocks[block.id].pointer = block.type === "pointer";

            currentUsedBlocks.add(block.id);

            if (!previousUsedBlocks.has(block.id)) {
                blocks[block.id].newlyAllocated = true;
            }
        });

        previousUsedBlocks = currentUsedBlocks;

        if (!files.some(file => file.inode === selectedInode)) {
            selectedInode = null;
        }

        updateDashboard(data.totals);

    } catch (error) {
        showMessage(
            "Cannot connect to C server. Make sure ./inode_server is running. " +
            error.message
        );
    }
}

/* ---------- FILE SELECTION ---------- */

function getSelectedFile() {
    const name = document.getElementById("filename").value.trim();

    const file = files.find(item => item.name === name);

    if (!file) {
        showMessage("File not found.");
        return null;
    }

    selectedInode = file.inode;
    return file;
}

/* ---------- CREATE FILE ---------- */


async function createFile() {
    const name = document.getElementById("filename").value.trim();
    const content = document.getElementById("fileContent").value;

    if (!name) {
        showMessage("Enter a filename.");
        addTerminalMessage("ERROR: Filename cannot be empty.", "error");
        return;
    }

    try {
        await postRequest("/create", {
            filename: name,
            content: content
        });

        await refreshDashboard();

        const file = files.find(item => item.name === name);

        if (file) selectedInode = file.inode;

        showMessage("File created successfully.");

        addTerminalMessage("CREATE: File '" + name + "' created successfully.");
        addTerminalMessage("Inode allocated: " + (file ? file.inode : "N/A"), "info");

        if (file) {
            addTerminalMessage(
                "Data blocks allocated: " + file.mapping.length,
                "info"
            );
        }

        updateDirectory();
        updateBlockGrid();
        updatePointerMapping();

    } catch (error) {
        showMessage(error.message);
        addTerminalMessage("CREATE FAILED: " + error.message, "error");
    }
}

/* ---------- OPEN FILE ---------- */

async function openFile() {
    const file = getSelectedFile();

    if (!file) return;

    try {
        await postRequest("/open", {
            filename: file.name
        });

        await refreshDashboard();
        showMessage("File opened successfully.");

    } catch (error) {
        showMessage(error.message);
    }
}

/* ---------- CLOSE FILE ---------- */

async function closeFile() {
    const file = getSelectedFile();

    if (!file) return;

    try {
        await postRequest("/close", {
            filename: file.name
        });

        await refreshDashboard();
        showMessage("File closed successfully.");

    } catch (error) {
        showMessage(error.message);
    }
}

/* ---------- READ FILE ---------- */

async function readFile() {
    const file = getSelectedFile();

    if (!file) return;

    try {
        const result = await postRequest("/read", {
            filename: file.name
        });

        document.getElementById("output").textContent =
            "File content: " + result.content;

        showMessage("File read successfully.");

    } catch (error) {
        showMessage(error.message);
    }
}

/* ---------- WRITE FILE ---------- */

async function writeFile() {
    const file = getSelectedFile();

    if (!file) return;

    const content = document.getElementById("fileContent").value;

    try {
        await postRequest("/write", {
            filename: file.name,
            content: content
        });

        await refreshDashboard();
        showMessage("File updated successfully.");

    } catch (error) {
        showMessage(error.message);
    }
}

/* ---------- DELETE FILE ---------- */

async function deleteFile() {
    const file = getSelectedFile();

    if (!file) return;

    try {
        await postRequest("/delete", {
            filename: file.name
        });

        selectedInode = null;

        document.getElementById("output").textContent = "";

        await refreshDashboard();
        showMessage("File deleted successfully.");

    } catch (error) {
        showMessage(error.message);
    }
}

/* ---------- RENAME FILE ---------- */

async function renameFile() {
    const file = getSelectedFile();

    if (!file) return;

    const newName = prompt("Enter the new filename:");

    if (!newName || !newName.trim()) return;

    try {
        await postRequest("/rename", {
            filename: file.name,
            newName: newName.trim()
        });

        document.getElementById("filename").value = newName.trim();

        await refreshDashboard();
        showMessage("File renamed successfully.");

    } catch (error) {
        showMessage(error.message);
    }
}

/* ---------- DASHBOARD UPDATE ---------- */


function updateDashboard(totals) {
    const totalInodes = totals ? totals.inodes : MAX_INODES;
    const usedInodes = totals ? totals.usedInodes : files.length;

    const totalBlocks = totals ? totals.blocks : MAX_BLOCKS;
    const usedBlocks = totals ? totals.usedBlocks :
        blocks.filter(block => block.used).length;

    const freeBlocks = totals ? totals.freeBlocks :
        totalBlocks - usedBlocks;

    // Update existing statistics
    setText("totalInodes", totalInodes);
    setText("usedInodes", usedInodes);

    setText("totalBlocks", totalBlocks);
    setText("usedBlocks", usedBlocks);
    setText("freeBlocks", freeBlocks);

    // Update storage usage bar
    const percentage = totalBlocks > 0
        ? (usedBlocks / totalBlocks) * 100
        : 0;

    const fill = document.getElementById("storageFill");

    if (fill) {
        fill.style.width = percentage + "%";
    }

    setText("storagePercentage", percentage.toFixed(1) + "%");
    setText("storageUsed", usedBlocks + " Used");
    setText("storageFree", freeBlocks + " Free");

    // Refresh dashboard sections
    updateInodeTable();
    updateDirectory();
    updateBlockGrid();
    updatePointerMapping();
    renderInodeExplorer();
}


/* ---------- INODE TABLE ---------- */

function updateInodeTable() {
    const table = document.getElementById("inodeTable");

    if (!table) return;

    if (files.length === 0) {
        table.innerHTML =
            '<tr><td colspan="5">No files created yet.</td></tr>';
        return;
    }

    table.innerHTML = files.map(file => `
        <tr>
            <td>${file.inode}</td>
            <td>${escapeHTML(file.name)}</td>
            <td>${file.size} bytes</td>
            <td>${file.permissions}</td>
            <td>${file.isOpen ? "Open" : "Closed"}</td>
        </tr>
    `).join("");
}

/* ---------- ROOT DIRECTORY ---------- */


function updateDirectory() {
    const directory = document.getElementById("directory");

    if (!directory) return;

    directory.innerHTML = "";

    if (files.length === 0) {
        directory.textContent = "No directory entries.";
        return;
    }

    files.forEach(file => {
        const item = document.createElement("div");

        item.className = "directory-item";

        if (file.inode === selectedInode) {
            item.classList.add("selected-file");
        }

        item.textContent =
            "📄 " + file.name + " | Inode: " + file.inode;

        item.addEventListener("click", () => selectFile(file.inode));

        directory.appendChild(item);
    });
}

/* ---------- DATA BLOCK GRID ---------- */



function updateBlockGrid() {
    const grid = document.getElementById("blockGrid");
    if (!grid) return;

    const selectedFile = files.find(
        file => file.inode === selectedInode
    );

    const selectedPhysicalBlocks = new Set();

    if (selectedFile) {
        selectedFile.mapping.forEach(item => {
            selectedPhysicalBlocks.add(item.physical);
        });
    }

    grid.innerHTML = blocks.map(block => {
        const isSelected = selectedPhysicalBlocks.has(block.id);

        return `
            <div class="block
                ${block.used ? "used" : ""}
                ${block.pointer ? "pointer" : ""}
                ${block.newlyAllocated ? "allocated" : ""}
                ${isSelected ? "selected-block" : ""}"
                title="${block.pointer ? "Pointer block" :
                    block.used ? "Data block" : "Free block"}">
                ${block.id}
            </div>
        `;
    }).join("");
}


/* ---------- POINTER MAPPING ---------- */

function updatePointerMapping() {
    const area = document.getElementById("pointerMapping");
    if (!area) return;

    const file = files.find(item => item.inode === selectedInode);

    if (!file) {
        area.textContent =
            "Select a file to view its pointer mapping.";
        return;
    }

    let text = `Filename: ${file.name}\n`;
    text += `Inode: ${file.inode}\n`;
    text += `File size: ${file.size} bytes\n\n`;

    text += "DIRECT POINTERS\n";

    file.direct.forEach((block, index) => {
        text += `Direct[${index}] → ${block === -1 ? "Empty" : "Block " + block}\n`;
    });

    text += "\nINDIRECT POINTERS\n";
    text += `Single indirect → ${file.single === -1 ? "Empty" : "Block " + file.single}\n`;
    text += `Double indirect → ${file.double === -1 ? "Empty" : "Block " + file.double}\n`;
    text += `Triple indirect → ${file.triple === -1 ? "Empty" : "Block " + file.triple}\n`;

    text += "\nLOGICAL TO PHYSICAL BLOCK MAPPING\n";

    if (file.mapping.length === 0) {
        text += "No data blocks allocated.";
    } else {
        file.mapping.forEach(item => {
            text +=
                `Logical block ${item.logical} → Physical block ${item.physical}\n`;
        });
    }

    area.textContent = text;
}

/* ---------- SELECT FILE ---------- */


function selectFile(inodeNumber) {
    const file = files.find(item => item.inode === inodeNumber);

    if (!file) return;

    selectedInode = file.inode;

    const filenameInput = document.getElementById("filename");

    if (filenameInput) {
        filenameInput.value = file.name;
    }

    updateDirectory();
    updateBlockGrid();
    updatePointerMapping();
    renderInodeExplorer();
}
function addTerminalMessage(message, type = "success") {
    const terminal = document.getElementById("terminalOutput");

    if (!terminal) return;

    const line = document.createElement("p");
    line.className = "terminal-" + type;

    const time = new Date().toLocaleTimeString();

    line.textContent = "[" + time + "] " + message;

    terminal.appendChild(line);

    terminal.scrollTop = terminal.scrollHeight;
}


/* ---------- HTML SAFETY ---------- */

function escapeHTML(value) {
    return String(value).replace(/[&<>"']/g, character => ({
        "&": "&amp;",
        "<": "&lt;",
        ">": "&gt;",
        '"': "&quot;",
        "'": "&#39;"
    })[character]);
}

/* ---------- INITIAL LOAD ---------- */

refreshDashboard();
// INTERACTIVE INODE EXPLORER

function displayPointer(value) {
    if (value === null || value === undefined || value === -1) {
        return "Not allocated";
    }

    if (Array.isArray(value)) {
        const validPointers = value.filter(
            pointer => pointer !== null && pointer !== -1
        );

        return validPointers.length
            ? validPointers.join(", ")
            : "Not allocated";
    }

    return value;
}

function renderInodeExplorer() {
    
    const fileContainer = document.getElementById("explorerFiles");
    if (!fileContainer) return;
    const selectedFile = files.find(
        file => file.inode === selectedInode
    );

    // Show all files in the directory
    if (files.length === 0) {
        fileContainer.textContent = "No files in the directory.";
    } else {
        fileContainer.innerHTML = "";

        files.forEach(file => {
            const button = document.createElement("button");

            button.className =
                "explorer-file" +
                (file.inode === selectedInode ? " active" : "");

            button.textContent = "📄 " + file.name;

            button.addEventListener("click", () => {
                selectFile(file.inode);
            });

            fileContainer.appendChild(button);
        });
    }

    if (!selectedFile) {
        document.getElementById("explorerFilename").textContent =
            "No file selected";

        document.getElementById("explorerInode").textContent =
            "Inode: --";

        document.getElementById("explorerSize").textContent =
            "File size: --";

        document.getElementById("directPointers").textContent = "--";
        document.getElementById("singlePointer").textContent = "--";
        document.getElementById("doublePointer").textContent = "--";
        document.getElementById("triplePointer").textContent = "--";

        document.getElementById("explorerBlocks").textContent =
            "Select a file to view its blocks.";

        return;
    }

    // Directory entry and inode information
    document.getElementById("explorerFilename").textContent =
        selectedFile.name;

    document.getElementById("explorerInode").textContent =
        "Inode: " + selectedFile.inode;

    document.getElementById("explorerSize").textContent =
        "File size: " + selectedFile.size + " bytes";

    // Inode pointer information
    document.getElementById("directPointers").textContent =
        displayPointer(selectedFile.direct);

    document.getElementById("singlePointer").textContent =
        displayPointer(selectedFile.single);

    document.getElementById("doublePointer").textContent =
        displayPointer(selectedFile.double);

    document.getElementById("triplePointer").textContent =
        displayPointer(selectedFile.triple);

    // Physical data block mapping
    const blockContainer =
        document.getElementById("explorerBlocks");

    if (!selectedFile.mapping || selectedFile.mapping.length === 0) {
        blockContainer.textContent = "No data blocks allocated.";
        return;
    }

    blockContainer.innerHTML = "";

    selectedFile.mapping.forEach(item => {
        const block = document.createElement("div");
        block.className = "explorer-block";

        block.innerHTML =
            "<strong>Block " + item.physical + "</strong>" +
            "<br><small>Logical: " + item.logical + "</small>";

        blockContainer.appendChild(block);
    });
}
