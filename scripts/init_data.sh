#!/bin/bash

echo "🚀 Initializing database directories for db_replication_sync"
echo "=============================================="

# Get the script directory (where this script is located)
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

echo "📁 Script directory: $SCRIPT_DIR"
echo "📁 Project directory: $PROJECT_DIR"

# Create data directory
DATA_DIR="$PROJECT_DIR/data"
echo "📁 Creating data directory: $DATA_DIR"

if [ -d "$DATA_DIR" ]; then
    echo "⚠️  Data directory already exists"
    echo "🗑️  Cleaning existing data directory..."
    rm -rf "$DATA_DIR"
fi

mkdir -p "$DATA_DIR"

if [ -d "$DATA_DIR" ]; then
    echo "✅ Data directory created successfully"
    echo "📂 Directory permissions:"
    ls -ld "$DATA_DIR"
else
    echo "❌ Failed to create data directory"
    exit 1
fi

echo ""
echo "✅ Database initialization complete!"
echo "🔧 You can now run './server' to start the sync server"
echo ""
